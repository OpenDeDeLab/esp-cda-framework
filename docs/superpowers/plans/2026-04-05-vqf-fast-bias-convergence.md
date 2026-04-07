# VQF 快速 Bias 收敛改造计划

**Goal:** 将 VQF yaw 在急停后的 bias 收敛时间从当前 ~12 秒降低到 < 1.5 秒。

**Root Cause:** 旋转期间 VQF 无法观测 Z 轴 bias（6D 物理限制）。停止后 Kalman 滤波器需要 ~12 秒重新收敛。实测数据见 `captures/vqf_yaw_guided.csv`。

**Strategy:** 两阶段快速注入 —— 开机标定 + 运动后 rest 触发时主动覆盖 bias。

---

## File Map

- Modify: `components/service_icm42688_vqf/service_icm42688_vqf.cpp`
- Modify: `components/service_icm42688_vqf/include/service_icm42688_vqf.h`
- Modify: `components/common_data_types/include/common_data_types.h`
- Modify: `components/app_coordinator/app_coordinator.c`

---

## Task 1: Add `calibrated` Field to Result Struct

**File:** `components/common_data_types/include/common_data_types.h`

- [ ] **Step 1:** In `icm42688_vqf_sample_t`, add a `calibrated` field after `rest_detected`:

```c
typedef struct {
    float quat6d_wxyz[4];
    vec3_f_t euler_deg;
    vec3_f_t gyro_radps;
    vec3_f_t accel_mps2;
    float acc_norm;
    float dt_s;
    float bias_radps[3];
    float bias_z_dps;
    uint64_t sample_timestamp_us;
    uint64_t update_duration_us;
    uint32_t overrun_count;
    bool rest_detected;
    bool calibrated;         // <-- NEW: true after startup calibration completes
    bool valid;
} icm42688_vqf_sample_t;
```

- [ ] **Step 2:** Run host build to verify:

```bash
bash scripts/test_host_poc.sh
```

- [ ] **Step 3:** Commit

```bash
git add components/common_data_types/include/common_data_types.h
git commit -m "feat(types): add calibrated flag to VQF sample"
```

---

## Task 2: Implement Fast Bias Convergence in Service

**File:** `components/service_icm42688_vqf/service_icm42688_vqf.cpp`

This is the core task. Three changes:
1. Use tuned VQFParams in `init()`
2. Add startup calibration phase at the beginning of the task
3. Add rest-triggered bias injection in the normal loop

### Step 1: Add new constants and state variables

Add inside the anonymous namespace, after the existing constants:

```cpp
// ===== Fast bias convergence =====
constexpr int kCalibrationSamples     = 500;   // 2 seconds @250Hz
constexpr int kCalibrationSkipSamples = 125;   // skip first 0.5s for sensor settle
constexpr int kRestRingBufSize        = 125;   // 0.5s sliding window for rest injection
constexpr double kCalibSigma          = 0.0005;  // startup: very high confidence
constexpr double kRestInjectSigma     = 0.002;   // rest inject: high confidence

vqf_real_t g_gyro_ring[kRestRingBufSize][3] = {};
int g_ring_idx   = 0;
int g_ring_count = 0;
bool g_was_resting = false;
bool g_calibrated  = false;
```

### Step 2: Add ring buffer helper functions

Add inside the anonymous namespace, before `icm_vqf_task`:

```cpp
void ring_push(const vqf_real_t gyr[3])
{
    g_gyro_ring[g_ring_idx][0] = gyr[0];
    g_gyro_ring[g_ring_idx][1] = gyr[1];
    g_gyro_ring[g_ring_idx][2] = gyr[2];
    g_ring_idx = (g_ring_idx + 1) % kRestRingBufSize;
    if (g_ring_count < kRestRingBufSize) {
        g_ring_count++;
    }
}

void ring_average(vqf_real_t out[3])
{
    out[0] = out[1] = out[2] = 0.0;
    for (int i = 0; i < g_ring_count; i++) {
        out[0] += g_gyro_ring[i][0];
        out[1] += g_gyro_ring[i][1];
        out[2] += g_gyro_ring[i][2];
    }
    if (g_ring_count > 0) {
        out[0] /= g_ring_count;
        out[1] /= g_ring_count;
        out[2] /= g_ring_count;
    }
}
```

### Step 3: Use tuned VQFParams in `service_icm42688_vqf_init()`

Replace the current VQF construction:

```cpp
// OLD:
g_vqf = new (std::nothrow) VQF(kSamplePeriodS);

// NEW:
VQFParams params;
params.biasSigmaRest = 0.01;          // default 0.03 -> faster rest convergence
params.biasForgettingTime = 50.0;     // default 100  -> forget old bias faster
params.restMinT = 1.0;                // default 1.5  -> detect rest sooner
g_vqf = new (std::nothrow) VQF(params, kSamplePeriodS);
```

Also reset the new state variables in init:

```cpp
g_ring_idx = 0;
g_ring_count = 0;
g_was_resting = false;
g_calibrated = false;
```

### Step 4: Rewrite `icm_vqf_task` with two phases

Replace the entire `icm_vqf_task` function:

```cpp
void icm_vqf_task(void *arg)
{
    (void) arg;

    // ===================================================================
    // Phase 1: Startup Calibration (blocking, ~2 seconds)
    //
    // User must keep the device still during this period.
    // Collect gyro samples, compute average, inject as initial bias.
    // VQF is also fed normally to warm up internal filters.
    // ===================================================================

    ESP_LOGI(kTag, "Startup bias calibration: hold still for 2 seconds...");

    double gyro_sum[3] = {0.0, 0.0, 0.0};
    int cal_count = 0;

    for (int i = 0; i < kCalibrationSamples; i++) {
#if defined(CONFIG_IDF_TARGET_LINUX)
        vTaskDelay(pdMS_TO_TICKS(10));
#else
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
#endif

        icm42688_raw_sample_t raw = {};
        icm42688_engineering_sample_t eng = {};
        if (hal_icm42688_read_raw(&raw) != ESP_OK) {
            continue;
        }
        if (hal_icm42688_convert_raw(&raw, &eng) != ESP_OK) {
            continue;
        }

        double gyr[3] = {
            static_cast<double>(eng.gyro_dps.x) * kDegToRad,
            static_cast<double>(eng.gyro_dps.y) * kDegToRad,
            static_cast<double>(eng.gyro_dps.z) * kDegToRad,
        };
        double acc[3] = {
            static_cast<double>(eng.accel_mps2.x),
            static_cast<double>(eng.accel_mps2.y),
            static_cast<double>(eng.accel_mps2.z),
        };

        // Feed VQF to warm up internal Butterworth filters
        g_vqf->update(gyr, acc);

        // Accumulate gyro after skip period (sensor settle)
        if (i >= kCalibrationSkipSamples) {
            gyro_sum[0] += gyr[0];
            gyro_sum[1] += gyr[1];
            gyro_sum[2] += gyr[2];
            cal_count++;
        }
    }

    if (cal_count > 0) {
        vqf_real_t init_bias[3] = {
            static_cast<vqf_real_t>(gyro_sum[0] / cal_count),
            static_cast<vqf_real_t>(gyro_sum[1] / cal_count),
            static_cast<vqf_real_t>(gyro_sum[2] / cal_count),
        };
        g_vqf->setBiasEstimate(init_bias, kCalibSigma);
        g_calibrated = true;
        ESP_LOGI(kTag, "Calibration done: bias=[%.5f, %.5f, %.5f] rad/s (%.3f, %.3f, %.3f dps)",
                 init_bias[0], init_bias[1], init_bias[2],
                 init_bias[0] * kRadToDeg, init_bias[1] * kRadToDeg, init_bias[2] * kRadToDeg);
    } else {
        ESP_LOGW(kTag, "Calibration failed: no valid samples collected");
    }

    // ===================================================================
    // Phase 2: Normal Operation with Rest Injection
    // ===================================================================

    while (true) {
#if defined(CONFIG_IDF_TARGET_LINUX)
        vTaskDelay(pdMS_TO_TICKS(10));
#else
        uint32_t notifications = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (notifications > 1) {
            g_overrun_count += (notifications - 1);
        }
#endif

        icm42688_raw_sample_t raw = {};
        icm42688_engineering_sample_t eng = {};
        if (hal_icm42688_read_raw(&raw) != ESP_OK) {
            continue;
        }
        if (hal_icm42688_convert_raw(&raw, &eng) != ESP_OK) {
            continue;
        }

        // Push current gyro into sliding window (before VQF update)
        vqf_real_t gyr_for_ring[3] = {
            static_cast<vqf_real_t>(eng.gyro_dps.x) * kDegToRad,
            static_cast<vqf_real_t>(eng.gyro_dps.y) * kDegToRad,
            static_cast<vqf_real_t>(eng.gyro_dps.z) * kDegToRad,
        };
        ring_push(gyr_for_ring);

        // Normal VQF processing (read -> convert -> update -> cache)
        (void) service_icm42688_vqf_process_sample(&eng);

        // Rest-triggered fast bias injection
        bool resting_now = g_vqf->getRestDetected();
        if (resting_now && !g_was_resting) {
            // Rest just detected after motion -> inject ring buffer average as bias
            if (g_ring_count >= kRestRingBufSize) {
                vqf_real_t avg_bias[3];
                ring_average(avg_bias);
                g_vqf->setBiasEstimate(avg_bias, kRestInjectSigma);
                ESP_LOGI(kTag, "Rest bias inject: [%.5f, %.5f, %.5f] rad/s",
                         avg_bias[0], avg_bias[1], avg_bias[2]);
            }
        }
        g_was_resting = resting_now;
    }
}
```

### Step 5: Set `calibrated` in `service_icm42688_vqf_process_sample`

In the existing `process_sample` function, add one line where the output fields are set:

```cpp
// After the existing line:
out.rest_detected = g_vqf->getRestDetected();
// Add:
out.calibrated = g_calibrated;
```

### Step 6: Build and verify

```bash
./scripts/idf.sh build
bash scripts/test_host_poc.sh
```

### Step 7: Commit

```bash
git add components/service_icm42688_vqf/service_icm42688_vqf.cpp
git commit -m "feat(vqf): add startup calibration and rest bias injection for fast yaw convergence"
```

---

## Task 3: Update Diagnostic Output

**File:** `components/app_coordinator/app_coordinator.c`

- [ ] **Step 1:** In the FULL diagnostic `printf`, add `calibrated` as a new field.

Update the CSV header:

```c
printf("roll,pitch,yaw,qw,qx,qy,qz,gx,gy,gz,ax,ay,az,anorm,bx,by,bz,dgz,rest,cal,dt,dur,overrun\n");
//                                                                              ^^^ NEW
```

Update the data printf (add `sample.calibrated` between rest and dt):

```c
printf("%.2f,%.2f,%.2f,"
       "%.4f,%.4f,%.4f,%.4f,"
       "%.5f,%.5f,%.5f,"
       "%.3f,%.3f,%.3f,%.3f,"
       "%.4f,%.4f,%.4f,"
       "%.6f,"
       "%d,%d,%.0f,%.0f,%lu\n",
       sample.euler_deg.x, sample.euler_deg.y, sample.euler_deg.z,
       sample.quat6d_wxyz[0], sample.quat6d_wxyz[1],
       sample.quat6d_wxyz[2], sample.quat6d_wxyz[3],
       sample.gyro_radps.x, sample.gyro_radps.y, sample.gyro_radps.z,
       sample.accel_mps2.x, sample.accel_mps2.y, sample.accel_mps2.z,
       sample.acc_norm,
       sample.bias_radps[0] * 57.2957795f,
       sample.bias_radps[1] * 57.2957795f,
       sample.bias_radps[2] * 57.2957795f,
       sample.gyro_radps.z - sample.bias_radps[2],
       sample.rest_detected ? 1 : 0,
       sample.calibrated ? 1 : 0,      // <-- NEW
       sample.dt_s * 1e6f,
       (float) sample.update_duration_us,
       (unsigned long) sample.overrun_count);
```

Also update the COMPACT format similarly.

- [ ] **Step 2:** Build

```bash
./scripts/idf.sh build
```

- [ ] **Step 3:** Commit

```bash
git add components/app_coordinator/app_coordinator.c
git commit -m "feat(diag): show calibration status in VQF output"
```

---

## Task 4: Validate on ESP32-C3

- [ ] **Step 1:** Flash

```bash
./scripts/idf.sh -p /dev/cu.usbmodem1301 flash
```

- [ ] **Step 2:** Startup calibration verification

Power on and hold still. Expected serial output:

```
I (xxx) ICM42688_VQF: Startup bias calibration: hold still for 2 seconds...
I (xxx) ICM42688_VQF: Calibration done: bias=[...] rad/s
```

After calibration completes:
- `cal` column should be `1`
- `bx,by,bz` should be stable from the first diagnostic line
- yaw should not drift visibly from the start

- [ ] **Step 3:** Rest injection verification

Rotate device ~90 degrees around Z axis, then stop abruptly. Observe:

```
Expected:
1. During rotation: rest=0, cal=1, yaw changes
2. After stopping:
   - ~1.0s later: "Rest bias inject: [...]" log appears
   - yaw stabilizes within 1-2 seconds total
   - dgz drops to noise floor (<0.005 dps) within 1-2 seconds
```

Compare to baseline: previously took ~12 seconds.

- [ ] **Step 4:** Guided capture for comparison

Repeat the same test protocol as `captures/vqf_yaw_guided.csv`:
- 30s settle → 5s rotate → 30s settle

Save new capture and compare settle_b yaw convergence time.

- [ ] **Step 5:** Edge case check — vibration during rest detection

Place device on a surface with mild vibration (e.g., near a running fan). Observe:
- rest detection should still trigger (may take slightly longer)
- bias injection should still happen
- No oscillation or instability in yaw

If rest detection fails to trigger (rest stays 0), consider increasing `restMinT` back to 1.5 or `restThGyr` to 3.0.

- [ ] **Step 6:** Commit validation result

```bash
git add captures/
git commit -m "test(vqf): validate fast bias convergence on hardware"
```

---

## Summary

| Parameter | Before | After |
|-----------|--------|-------|
| `biasSigmaRest` | 0.03 (default) | 0.01 |
| `biasForgettingTime` | 100 (default) | 50 |
| `restMinT` | 1.5 (default) | 1.0 |
| Startup calibration | none | 2s collect → setBiasEstimate(σ=0.0005) |
| Rest injection | none | ring avg → setBiasEstimate(σ=0.002) |
| **Expected yaw convergence** | **~12 seconds** | **< 1.5 seconds** |
| Steady-state yaw drift | ~0.3°/min | ~0.3°/min (unchanged, 6D limit) |

---

## Risks

### Risk 1: Rest injection during micro-vibration

If the device stops on a vibrating surface, the gyro ring buffer average may include motion data, leading to an inaccurate bias injection.

Mitigation: The ring buffer is 0.5s long. VQF's rest detection already requires 1.0s of consistent low-motion signal. By the time rest triggers, the ring buffer's most recent 0.5s should be genuinely static. If this proves insufficient, add a guard:

```cpp
// Only inject if acc_norm is close to gravity (device is truly static)
float an = accel_norm(eng.accel_mps2);
if (resting_now && !g_was_resting && g_ring_count >= kRestRingBufSize
    && std::fabs(an - 9.80665f) < 0.3f) {
    // inject
}
```

### Risk 2: Startup calibration while device is moving

If the user moves the device during the 2s calibration window, the injected bias will be wrong.

Mitigation: Add a post-calibration sanity check:

```cpp
// After computing init_bias, check if gyro variance was too high
// If so, skip injection and let VQF converge normally
double var = compute_variance(samples);
if (var > threshold) {
    ESP_LOGW(kTag, "Calibration skipped: device was not stationary");
}
```

This is optional for the first iteration. The primary use case assumes the user knows to hold still at startup.

### Risk 3: setBiasEstimate sigma too small locks bias

If `kCalibSigma` (0.0005) is too small, the Kalman filter will resist updating the bias even when it should (e.g., after temperature change).

Mitigation: The `biasForgettingTime = 50` ensures P grows over time, so the filter will eventually adapt. If this is still too slow, increase `kCalibSigma` to 0.001.
