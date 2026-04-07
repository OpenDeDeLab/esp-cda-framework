# VQF Yaw Drift Diagnostics Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 增强当前 `ICM42688 + VQF 250Hz` 的诊断输出，特别是围绕 `yaw` 漂移问题，加入足够的输入、bias、去偏残差、时序和 overrun 信号，方便后续做严格排查。

**Architecture:** 不改官方 VQF 核心算法，不改高频采样链路的基本结构；只增强 `service_icm42688_vqf` 的统计字段和 `app_coordinator` 的诊断输出策略。通过 Kconfig 控制诊断级别，调试阶段用 FULL 模式 + 更高串口波特率，完成定位后再切回 COMPACT/OFF。

**Tech Stack:** ESP-IDF, FreeRTOS, GPTimer, official VQF C++ library, ESP32-C3, Unity host tests, UART console

---

## File Map

- Modify: `components/common_data_types/include/common_data_types.h`
- Modify: `components/service_icm42688_vqf/include/service_icm42688_vqf.h`
- Modify: `components/service_icm42688_vqf/service_icm42688_vqf.cpp`
- Modify: `components/app_coordinator/Kconfig`
- Modify: `components/app_coordinator/app_coordinator.c`
- Modify: `sdkconfig.defaults`
- Modify: `tests/host_poc/main/test_app_main.c`

## Task 1: Add Overrun Counter to VQF Result Type

**Files:**
- Modify: `components/common_data_types/include/common_data_types.h`
- Test: `tests/host_poc/main/test_app_main.c`

- [ ] **Step 1: Extend the VQF result struct**

Add one field to `icm42688_vqf_sample_t`:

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
    bool valid;
} icm42688_vqf_sample_t;
```

- [ ] **Step 2: Build host to verify the type change is harmless**

Run:

```bash
bash scripts/test_host_poc.sh
```

Expected:
- host build still succeeds

- [ ] **Step 3: Commit**

```bash
git add components/common_data_types/include/common_data_types.h tests/host_poc/main/test_app_main.c
git commit -m "feat(vqf): add overrun counter to VQF sample type"
```

## Task 2: Detect Overruns in the 250 Hz VQF Task

**Files:**
- Modify: `components/service_icm42688_vqf/service_icm42688_vqf.cpp`
- Test: `tests/host_poc/main/test_app_main.c`

- [ ] **Step 1: Add a service-level overrun counter**

At file scope:

```cpp
uint32_t g_overrun_count = 0;
```

- [ ] **Step 2: Count missed timer notifies**

In the task loop, replace the plain take call with a count-aware version:

```cpp
uint32_t notifications = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
if (notifications > 1) {
    g_overrun_count += (notifications - 1);
}
```

Reason:
- if the task receives more than one notify before it wakes and completes a cycle,
  the high-rate loop is not keeping up with the timer cadence

- [ ] **Step 3: Write the overrun count into the cached result**

When filling `icm42688_vqf_sample_t`:

```cpp
out.overrun_count = g_overrun_count;
```

- [ ] **Step 4: Add a small host-level state regression test**

Add a wrapper-oriented test that at least verifies `overrun_count` defaults to zero for directly injected samples.

- [ ] **Step 5: Run host tests**

Run:

```bash
bash scripts/test_host_poc.sh
```

Expected:
- all tests pass

- [ ] **Step 6: Commit**

```bash
git add components/service_icm42688_vqf/service_icm42688_vqf.cpp tests/host_poc/main/test_app_main.c
git commit -m "feat(vqf): count task overruns in diagnostics"
```

## Task 3: Add Diagnostic Output Level Kconfig

**Files:**
- Modify: `components/app_coordinator/Kconfig`

- [ ] **Step 1: Add a diagnostic level choice gated by VQF mode**

Append a new choice:

```kconfig
choice APP_VQF_DIAG_LEVEL
    prompt "VQF diagnostic output detail level"
    depends on APP_USE_VQF_SERVICE
    default APP_VQF_DIAG_FULL

config APP_VQF_DIAG_COMPACT
    bool "Compact: euler + rest + timing"

config APP_VQF_DIAG_FULL
    bool "Full: euler + quat + raw_input + bias_xyz + debiased_gyr_z + timing"

config APP_VQF_DIAG_OFF
    bool "No diagnostic output"

endchoice
```

- [ ] **Step 2: Build target to verify Kconfig integration**

Run:

```bash
./scripts/idf.sh build
```

Expected:
- target build succeeds
- `menuconfig` / generated config sees the new options

- [ ] **Step 3: Commit**

```bash
git add components/app_coordinator/Kconfig
git commit -m "feat(app): add VQF diagnostic level config"
```

## Task 4: Expand Diagnostics to Full CSV Output

**Files:**
- Modify: `components/app_coordinator/app_coordinator.c`

- [ ] **Step 1: Add a one-time CSV header print when VQF mode starts**

On startup, before entering the main loop, print:

```c
printf("\n=== VQF Diagnostics ===\n");
printf("Sensor ODR: 500 Hz\n");
printf("VQF update rate: 250 Hz (Ts=0.004)\n");
printf("VQF precision: %s\n",
#ifdef VQF_SINGLE_PRECISION
       "float"
#else
       "double"
#endif
);
printf("CSV header follows:\n");
```

Then print one of the CSV headers depending on config:

```c
#if CONFIG_APP_VQF_DIAG_FULL
printf("roll,pitch,yaw,qw,qx,qy,qz,gx,gy,gz,ax,ay,az,anorm,bx,by,bz,dgz,rest,dt,dur,overrun\n");
#elif CONFIG_APP_VQF_DIAG_COMPACT
printf("roll,pitch,yaw,rest,bias_z_dps,dt,dur,overrun\n");
#endif
```

- [ ] **Step 2: Implement FULL mode output**

Print the full 22-field CSV line:

```c
printf("%.2f,%.2f,%.2f,"
       "%.4f,%.4f,%.4f,%.4f,"
       "%.5f,%.5f,%.5f,"
       "%.3f,%.3f,%.3f,%.3f,"
       "%.4f,%.4f,%.4f,"
       "%.6f,"
       "%d,%.0f,%.0f,%lu\n",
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
       sample.dt_s * 1e6f,
       (float)sample.update_duration_us,
       (unsigned long)sample.overrun_count);
```

Notes:
- `dgz` is the critical field for yaw drift diagnosis
- it should approach zero when the device is static and bias estimation has converged

- [ ] **Step 3: Implement COMPACT mode output**

```c
printf("%.3f,%.3f,%.3f,%d,%.4f,%.0f,%.0f,%lu\n",
       sample.euler_deg.x,
       sample.euler_deg.y,
       sample.euler_deg.z,
       sample.rest_detected ? 1 : 0,
       sample.bias_z_dps,
       sample.dt_s * 1e6f,
       (float)sample.update_duration_us,
       (unsigned long)sample.overrun_count);
```

- [ ] **Step 4: Implement OFF mode**

Do not print diagnostic lines when `CONFIG_APP_VQF_DIAG_OFF` is enabled.

- [ ] **Step 5: Build target**

Run:

```bash
./scripts/idf.sh build
```

Expected:
- build passes
- no warnings from format specifiers

- [ ] **Step 6: Commit**

```bash
git add components/app_coordinator/app_coordinator.c
git commit -m "feat(app): add full VQF yaw diagnostics output"
```

## Task 5: Increase UART Baud Rate for Full Diagnostics

**Files:**
- Modify: `sdkconfig.defaults`

- [ ] **Step 1: Change console/monitor baud to 921600**

Ensure these defaults exist:

```ini
CONFIG_ESP_CONSOLE_UART_BAUDRATE=921600
CONFIG_CONSOLE_UART_BAUDRATE=921600
CONFIG_ESPTOOLPY_MONITOR_BAUD=921600
CONFIG_MONITOR_BAUD=921600
```

- [ ] **Step 2: Reconfigure and build**

Run:

```bash
./scripts/idf.sh build
```

Expected:
- target build succeeds
- no config conflicts

- [ ] **Step 3: Commit**

```bash
git add sdkconfig.defaults
git commit -m "chore(debug): raise UART baud for VQF diagnostics"
```

## Task 6: Raise Diagnostic Print Rate for Debug Sessions

**Files:**
- Modify: `components/app_coordinator/app_coordinator.c`

- [ ] **Step 1: Change diagnostic interval from 20 ms to 10 ms**

Use:

```c
if (esp_timer_get_time() - s_last_diag_us >= 10000) {  // 100 Hz
```

- [ ] **Step 2: Leave high-rate fusion loop unchanged**

Do not change:
- `GPTimer` period
- `VQF Ts`
- `ICM` ODR

Only the print interval changes.

- [ ] **Step 3: Build target**

Run:

```bash
./scripts/idf.sh build
```

Expected:
- build passes

- [ ] **Step 4: Commit**

```bash
git add components/app_coordinator/app_coordinator.c
git commit -m "chore(debug): raise VQF diagnostics output to 100Hz"
```

## Task 7: Add Focused Wrapper Regression for `dgz`-Relevant Fields

**Files:**
- Modify: `tests/host_poc/main/test_app_main.c`

- [ ] **Step 1: Extend wrapper tests to verify gyro/bias fields are populated**

For static no-motion test, assert:

```c
TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, out.gyro_radps.z);
TEST_ASSERT_TRUE(isfinite(out.bias_radps[2]));
```

- [ ] **Step 2: Extend the gyro-offset test to verify bias visibility**

For static `gyro_dps.z = 0.3f`, assert:

```c
TEST_ASSERT_FLOAT_WITHIN(0.2f, 0.3f, out.bias_z_dps);
TEST_ASSERT_TRUE(out.rest_detected);
```

- [ ] **Step 3: Run host tests**

Run:

```bash
bash scripts/test_host_poc.sh
```

Expected:
- all tests pass

- [ ] **Step 4: Commit**

```bash
git add tests/host_poc/main/test_app_main.c
git commit -m "test(vqf): expand diagnostics field coverage"
```

## Task 8: Run Target Debug Protocol

**Files:**
- No code changes required unless fixes are needed

- [ ] **Step 1: Flash the debug build**

Run:

```bash
./scripts/idf.sh -p /dev/cu.usbmodem1301 flash
```

- [ ] **Step 2: Monitor at 921600 baud**

Run:

```bash
./scripts/idf.sh -p /dev/cu.usbmodem1301 -b 921600 monitor
```

- [ ] **Step 3: Perform the first diagnosis sequence**

Sequence:

1. 静止放平 30 秒
2. 绕 Z 轴转动到另一个角度
3. 迅速停住
4. 再静止 30 秒

- [ ] **Step 4: Save the CSV output to file**

Use terminal redirection or monitor capture and save the raw CSV for analysis.

- [ ] **Step 5: Analyze these exact fields first**

Priority order:

1. `dgz`
2. `bz`
3. `rest`
4. `overrun`
5. `dt`
6. `dur`

Expected interpretation:

- if `rest=1` and `dgz` stays far from zero, yaw drift is being driven by residual de-biased gyro Z
- if `overrun` grows, timing budget is being exceeded
- if `dt` is unstable, sample timing is compromised

## Task 9: Decide Next Branch Based on Evidence

**Files:**
- Modify as needed based on real findings

- [ ] **Step 1: If `overrun` grows, profile before touching algorithm**

Only then evaluate:
- `VQF_SINGLE_PRECISION`
- task stack/priority adjustments

- [ ] **Step 2: If `rest=1` but `dgz` does not settle, focus on bias strategy**

Potential next experiments:
- longer static initialization
- exposing full bias xyz trend
- evaluating rest thresholds

- [ ] **Step 3: If `dgz` settles but `yaw` still creeps, inspect Euler vs quaternion interpretation**

Potential next experiments:
- compare quaternion stability to Euler yaw
- verify ZYX conversion assumptions

- [ ] **Step 4: Document the observed root cause before changing logic**

Do not change the algorithm before the captured evidence points to one dominant cause.
