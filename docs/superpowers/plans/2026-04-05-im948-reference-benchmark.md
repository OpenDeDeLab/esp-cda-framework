# IM948 Reference Benchmark Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 建立一条可持续迭代的离线 benchmark 分析链路，用 `ICM42688` 的 6 轴数据去重放多种 6D 姿态算法，并以 `IM948` 四元数作为 reference，最终选出最接近 `IM948` 输出风格的算法与参数组合。

**Architecture:** 基础数据采集链已经稳定后，本计划把工作拆成三层：`dataset QA`、`preprocessing & scoring`、`algorithm replay & search`。所有算法都走同一套时间对齐、固定刚体对齐和指标体系，避免“谁的数据前处理更占便宜”这种伪优势。

**Tech Stack:** ESP-IDF, FreeRTOS, GPTimer, Python 3.9, CSV, NumPy-style数值计算（纯 Python 起步，可后续引入 NumPy）, quaternion metrics, VQF, Mahony, Madgwick

---

## File Map

- Modify: `docs/superpowers/specs/2026-04-05-im948-reference-benchmark-design.md`
- Create: `scripts/benchmark_dataset_checks.py`
- Modify: `scripts/benchmark_metrics.py`
- Modify: `scripts/benchmark_replay.py`
- Create: `scripts/benchmark_align.py`
- Create: `scripts/benchmark_algorithms.py`
- Create: `scripts/benchmark_search.py`
- Create: `scripts/benchmark_report.py`
- Create: `tests/scripts/test_benchmark_dataset_checks.py`
- Modify: `tests/scripts/test_benchmark_metrics.py`
- Create: `tests/scripts/test_benchmark_align.py`
- Create: `tests/scripts/test_benchmark_algorithms.py`
- Create: `captures/reports/` (generated output directory, no source control requirement)

## Algorithm Execution Policy

本计划的执行顺序不是“把所有算法先粗糙加进去再一起看”，而是按**单算法流水线**推进：

1. **Research**
   - 阅读算法论文 / README / GitHub demo
   - 明确输入单位、状态定义、默认参数、已知局限
2. **Integrate**
   - 用统一 replay 接口接入
   - 用最小测试验证输出格式、静止行为、基本稳定性
3. **Tune**
   - 先在训练场景上做粗搜索
   - 再做局部细化
   - 绝不在验证集上边看边调
4. **Freeze**
   - 冻结该算法的参数、`tau*`、`q_align`
   - 生成单算法报告
5. **Advance**
   - 只有前一个算法完成冻结后，才进入下一个算法

这意味着：

- 不会同时对多个算法做深调参
- 每个算法都会先出一份单独的“最佳参数”报告
- 最终总榜只使用每个算法的**冻结最佳版本**

## Benchmark Sanity Review Gates

在执行过程中，benchmark 本身也要被不断审查，而不是默认“指标一跑出来就可信”。

### Mandatory Sanity Checks

每轮算法评估后，至少检查：

1. `tau*` 是否总是顶到搜索边界  
   - 若大量场景都命中边界，说明延迟模型或时间轴有问题
2. `q_align` 是否出现不合理姿态  
   - 尤其不能把 yaw 绝对对齐假装估出来
3. `static` 场景是否出现反常  
   - 例如基线算法在静止段 quaternion 误差异常大
4. 排名是否严重违背直觉  
   - 例如“纯积分”在大多数动态场景全面碾压融合算法
5. 增加滤波后是否只是通过大延迟换来更低误差  
   - 如果是，就不能直接判为改进

### Stop Conditions

如果出现以下任一情况，必须暂停执行并向用户报告，而不是继续扩展算法：

- 两个以上 sanity checks 同时失败
- `tau*` 大范围贴边且不稳定
- `q_align` 结果对不同场景严重不一致
- 总榜和场景级结果长期互相矛盾
- 每加一个算法都在暴露 benchmark 体系的问题而不是算法差异

也就是说：

- **如果 benchmark 本身不合理，就先修 benchmark**
- **不要硬把错误评判体系跑成“算法排名”**

## Algorithm Order

建议顺序固定为：

1. `integrator_bias`
2. `complementary_filter`
3. `Mahony`
4. `Madgwick`
5. `VQF`

原因：

- 先从最简单的基线开始，建立可解释参考
- 再到传统互补滤波族
- 再到梯度下降族
- 最后到当前最强的候选 `VQF`

如果某一算法在“研究”阶段就发现不适合当前数据条件，应在报告里明确写出原因后跳过，不硬上。

## Per-Algorithm Enhancement Ladder

每个算法在完成“基础版”之后，都允许按同一梯度继续试增强版本，但必须一层一层加，不能混着上：

1. **Base**
   - 只用该算法最核心的标准形式
2. **Input Filter**
   - 固定输入低通
   - 只允许分别测试：
     - accel low-pass
     - gyro low-pass
3. **Adaptive Weight / Gating**
   - 例如动态时减小 accel 权重
   - 或静止时强化 bias 更新
4. **Output Smoothing**
   - 仅作为最终输出风格模仿
   - 必须和延迟一起报告

规则：

- 每次只增加一种增强
- 增强版本必须和基础版在同一验证集对比
- 若增强只在单个场景有效、但整体退化，则丢弃
- 若增强显著改善且不会把 benchmark 变成“靠延迟作弊”，才进入冻结候选

特别注意：

- 允许测试滤波器
- 但滤波器不能被默认视为“改进”
- 必须通过 `delay-aware metrics` 和场景泛化能力来证明它是真的更像 IM948

### Responsibilities

- `benchmark_dataset_checks.py`
  - 输入 CSV 健康检查
  - 统计采样频率、时间戳抖动、IM948 有效更新率、overrun
  - 给出“可用 / 需重录 / 需人工检查”结论

- `benchmark_align.py`
  - 固定时间延迟估计
  - 固定刚体姿态对齐（`q_align`）
  - 片段级固定 yaw offset
  - 四元数符号连续化
  - 重采样到 reference 时间轴

- `benchmark_algorithms.py`
  - 定义统一 replay 接口
  - 实现 VQF / Mahony / Madgwick / 简单互补滤波

- `benchmark_metrics.py`
  - quaternion angle error
  - Euler RMSE
  - static drift
  - stop-settle time
  - 延迟相关指标

- `benchmark_search.py`
  - 参数搜索和评估循环
  - 训练/验证切分
  - 冻结 `tau*` 与 `q_align`

- `benchmark_report.py`
  - 输出总榜、Yaw 专项榜、低延迟榜
  - 输出每个场景的明细指标和候选参数

- `benchmark_replay.py`
  - CLI 入口
  - 串起 dataset checks -> align -> replay -> score -> report

## Task 1: Lock Down Dataset Quality Gates

**Files:**
- Create: `scripts/benchmark_dataset_checks.py`
- Create: `tests/scripts/test_benchmark_dataset_checks.py`

- [ ] **Step 1: 写 dataset QA 测试，锁定输出字段**

```python
def test_dataset_check_reports_expected_fields():
    rows = [
        {"capture_t_us": "0", "im948_t_us": "0", "overrun": "0"},
        {"capture_t_us": "2000", "im948_t_us": "1000", "overrun": "0"},
    ]
    summary = summarize_dataset(rows, expected_seconds=1)
    assert "capture_dt_us_mean" in summary
    assert "im948_hz_est" in summary
    assert "usable" in summary
```

- [ ] **Step 2: 跑测试确认先红**

Run:

```bash
./scripts/with-idf.sh python tests/scripts/test_benchmark_dataset_checks.py
```

Expected:
- FAIL because helper does not exist

- [ ] **Step 3: 实现 `summarize_dataset()`**

需要至少输出：

```python
{
    "row_count": ...,
    "capture_dt_us_mean": ...,
    "capture_dt_us_min": ...,
    "capture_dt_us_max": ...,
    "icm_hz_est": ...,
    "im948_unique_rows": ...,
    "im948_hz_est": ...,
    "final_overrun": ...,
    "usable": True or False,
    "notes": [...],
}
```

- [ ] **Step 4: 定义第一版硬门槛**

门槛写死为：

```python
usable = (
    abs(capture_dt_us_mean - 2000.0) <= 100.0
    and final_overrun == 0
    and im948_hz_est >= 200.0
)
```

说明：
- `ICM` 必须接近 `500 Hz`
- `IM948` 必须至少有可用的高频 reference
- 若不达标，只能用于调试，不进入算法排名

- [ ] **Step 5: 跑测试确认转绿**

Run:

```bash
./scripts/with-idf.sh python tests/scripts/test_benchmark_dataset_checks.py
```

Expected:
- PASS

- [ ] **Step 6: 提交本任务**

```bash
git add scripts/benchmark_dataset_checks.py tests/scripts/test_benchmark_dataset_checks.py
git commit -m "feat: add benchmark dataset quality checks"
```

## Task 2: Build Fixed Quaternion Hygiene and Alignment Layer

**Files:**
- Create: `scripts/benchmark_align.py`
- Create: `tests/scripts/test_benchmark_align.py`
- Modify: `scripts/benchmark_metrics.py`

- [ ] **Step 1: 写对齐层测试，先锁定行为**

```python
def test_make_quaternion_sign_continuous_flips_only_when_needed():
    quats = [[1, 0, 0, 0], [-1, 0, 0, 0]]
    fixed = make_quaternion_sign_continuous(quats)
    assert fixed[0] == [1, 0, 0, 0]
    assert fixed[1] == [1, 0, 0, 0]
```

```python
def test_apply_fixed_time_shift_moves_algorithm_timestamps():
    algo_ts = [0, 2000, 4000]
    shifted = apply_fixed_time_shift_us(algo_ts, 1000)
    assert shifted == [1000, 3000, 5000]
```

- [ ] **Step 2: 跑测试确认先红**

Run:

```bash
./scripts/with-idf.sh python tests/scripts/test_benchmark_align.py
```

Expected:
- FAIL because module does not exist

- [ ] **Step 3: 实现四元数基础工具**

必须实现：

```python
def normalize_quaternion(q): ...
def make_quaternion_sign_continuous(quats): ...
def quaternion_angle_error_deg(q_ref, q_test): ...
```

- [ ] **Step 4: 实现固定时间平移工具**

```python
def apply_fixed_time_shift_us(timestamps_us, tau_us): ...
```

- [ ] **Step 5: 先只实现“常数延迟搜索骨架”**

```python
def search_constant_delay_us(candidate_us, score_fn):
    best_tau = None
    best_score = None
    for tau in candidate_us:
        score = score_fn(tau)
        if best_score is None or score < best_score:
            best_tau = tau
            best_score = score
    return best_tau, best_score
```

- [ ] **Step 6: 加入固定刚体对齐占位接口**

第一版先定义接口，不急着做复杂求解：

```python
def estimate_fixed_alignment_quaternion(reference_quats, candidate_quats):
    import warnings
    warnings.warn("q_align is identity placeholder, benchmark results are not valid yet")
    return [1.0, 0.0, 0.0, 0.0]
```

说明：
- 先把管线打通
- 第二轮再升级为真实 `q_align` 求解

- [ ] **Step 7: 跑测试确认转绿**

Run:

```bash
./scripts/with-idf.sh python tests/scripts/test_benchmark_align.py
./scripts/with-idf.sh python tests/scripts/test_benchmark_metrics.py
```

Expected:
- PASS

- [ ] **Step 8: 提交本任务**

```bash
git add scripts/benchmark_align.py scripts/benchmark_metrics.py tests/scripts/test_benchmark_align.py tests/scripts/test_benchmark_metrics.py
git commit -m "feat: add benchmark alignment primitives"
```

## Task 3: Define the Algorithm Replay Interface

**Files:**
- Create: `scripts/benchmark_algorithms.py`
- Create: `tests/scripts/test_benchmark_algorithms.py`

- [ ] **Step 1: 写统一 replay 接口测试**

```python
def test_algorithm_runner_returns_quaternion_per_reference_timestamp():
    dataset = {
        "icm": [{"t_us": 0, "gyr": [0, 0, 0], "acc": [0, 0, 9.80665]}],
        "reference_t_us": [0],
    }
    result = replay_algorithm("integrator_bias", dataset, {})
    assert "quat" in result
    assert len(result["quat"]) == 1
```

- [ ] **Step 2: 跑测试确认先红**

Run:

```bash
./scripts/with-idf.sh python tests/scripts/test_benchmark_algorithms.py
```

Expected:
- FAIL because runner does not exist

- [ ] **Step 3: 定义统一 replay 协议**

要求每个算法返回：

```python
{
    "quat": [[w, x, y, z], ...],
    "euler_deg": [[roll, pitch, yaw], ...],
    "meta": {"name": "...", "params": {...}},
}
```

- [ ] **Step 4: 实现第一个最简单基线**

先做：

```python
def replay_integrator_bias(dataset, params):
    # naive gyro integration + optional static accel roll/pitch correction placeholder
```

作用：
- 给 pipeline 一个最小可运行基线
- 后面所有算法都和它共用输出格式

- [ ] **Step 5: 补上显式互补滤波基线**

实现：

```python
def replay_complementary_filter(dataset, params):
    # simple roll/pitch gravity correction + gyro integration baseline
```

说明：
- 这一步是为了保证 spec 和 plan 保持一致
- 不把“互补滤波”隐含地塞进 `integrator_bias`

- [ ] **Step 6: 跑测试确认转绿**

Run:

```bash
./scripts/with-idf.sh python tests/scripts/test_benchmark_algorithms.py
```

Expected:
- PASS

- [ ] **Step 7: 提交本任务**

```bash
git add scripts/benchmark_algorithms.py tests/scripts/test_benchmark_algorithms.py
git commit -m "feat: define benchmark algorithm replay interface"
```

## Task 4: Upgrade Replay Entry Point Into a Real Analysis Pipeline

**Files:**
- Modify: `scripts/benchmark_replay.py`
- Modify: `scripts/benchmark_metrics.py`

- [ ] **Step 1: 让 `benchmark_replay.py` 接收真实场景文件**

CLI 形态：

```bash
./scripts/with-idf.sh python scripts/benchmark_replay.py captures/static_30s.csv
```

输出必须至少包含：
- dataset summary
- selected algorithm
- delay-aware metrics

- [ ] **Step 2: 在 replay 里先串起三层**

顺序固定为：

1. dataset checks
2. quaternion hygiene
3. algorithm replay
4. metrics

- [ ] **Step 3: 输出第一版指标**

至少输出：

```text
quaternion_mean_deg
quaternion_p95_deg
roll_rmse_deg
pitch_rmse_deg
yaw_rmse_deg
tau_us
static_drift_deg_per_s
```

- [ ] **Step 4: 加入“数据不可用时直接中止”的逻辑**

若 dataset QA 不通过，输出：

```text
dataset usable: false
reason: ...
```

而不是继续做算法比较

- [ ] **Step 5: 跑当前真实数据 smoke check**

Run:

```bash
./scripts/with-idf.sh python scripts/benchmark_replay.py captures/static_30s.csv
./scripts/with-idf.sh python scripts/benchmark_replay.py captures/benchmark_yaw_step_stop_40s_20260405_181141.csv
```

Expected:
- 都能成功输出 summary
- 不 crash

- [ ] **Step 6: 提交本任务**

```bash
git add scripts/benchmark_replay.py scripts/benchmark_metrics.py
git commit -m "feat: wire benchmark replay pipeline"
```

## Task 5: Add the First Real Algorithms

**Files:**
- Modify: `scripts/benchmark_algorithms.py`
- Create: `captures/reports/algorithm_research/`

- [ ] **Step 1: 加 VQF replay**

要求：
- 使用与板端一致的输入假设
- `gyro` 用 `rad/s`
- `acc` 用 `m/s²`
- 先支持 `250 Hz` 和 `500 Hz` 数据重放

- [ ] **Step 1.5: 显式检查 VQF 依赖**

先检查环境里是否具备 VQF 所需依赖。

Run:

```bash
./scripts/with-idf.sh python - <<'PY'
import importlib
mods = ["vqf", "ahrs"]
print({m: importlib.util.find_spec(m) is not None for m in mods})
PY
```

Expected:
- 至少有一条可行路径
- 若都不可用，必须在任务里明确补安装步骤或改为本地 vendor 绑定

- [ ] **Step 2: 加 Mahony replay**

参数至少支持：

```python
{"kp": ..., "ki": ...}
```

- [ ] **Step 3: 加 Madgwick replay**

参数至少支持：

```python
{"beta": ...}
```

- [ ] **Step 4: 给每个算法留统一参数入口**

```python
def replay_algorithm(name, dataset, params): ...
```

- [ ] **Step 5: 用 `static + roll_slow + yaw_step_stop` 先跑一轮**

目标不是立即找最优，而是确认：
- VQF / Mahony / Madgwick 都能完整跑通
- 指标体系能区分它们

- [ ] **Step 6: 提交本任务**

```bash
git add scripts/benchmark_algorithms.py
git commit -m "feat: add initial benchmark replay algorithms"
```

## Task 5A: Research and Freeze `integrator_bias`

**Files:**
- Modify: `scripts/benchmark_algorithms.py`
- Create: `captures/reports/algorithm_research/integrator_bias.md`

- [ ] **Step 1: 写 integrator 基线研究笔记**

记录：

- 输入：gyro 积分 + 固定 bias
- 优点：最小基线、解释性强
- 缺点：没有重力修正、yaw/roll/pitch 都会漂

- [ ] **Step 2: 只调一个最小参数集**

先调：

```python
bias_dps in {
    [0,0,0],
    [estimated static bias],
}
```

- [ ] **Step 3: 在训练场景粗搜**

训练场景：
- `static_30s.csv`
- `roll_slow_30s.csv`
- `benchmark_yaw_step_stop_40s_20260405_181141.csv`

- [ ] **Step 4: 冻结最佳参数并写报告**

报告至少包含：
- 最佳参数
- 训练结果
- 验证结果
- 是否值得作为后续强基线保留

- [ ] **Step 4.5: 按增强梯度测试一轮**

只允许尝试：

```python
base
base + accel low-pass
base + gyro low-pass
```

若增强版本不能在验证集稳定优于基础版，则明确丢弃。

- [ ] **Step 5: 提交**

```bash
git add captures/reports/algorithm_research/integrator_bias.md scripts/benchmark_algorithms.py
git commit -m "docs: freeze integrator bias baseline"
```

## Task 5B: Research and Freeze `complementary_filter`

**Files:**
- Modify: `scripts/benchmark_algorithms.py`
- Create: `captures/reports/algorithm_research/complementary_filter.md`

- [ ] **Step 1: 调研互补滤波**

必须记录：
- 低频依赖加速度
- 高频依赖陀螺
- 适合 `roll/pitch`
- `yaw` 基本仍靠积分

- [ ] **Step 2: 定义参数搜索范围**

```python
acc_gain in [0.005, 0.01, 0.02, 0.05, 0.1]
```

- [ ] **Step 3: 先在 `static + roll_slow + pitch_slow` 上粗搜**

- [ ] **Step 4: 再在 `yaw_step_stop` 上检查副作用**

- [ ] **Step 5: 冻结最佳参数并写单算法报告**

- [ ] **Step 5.5: 增加一个增强轮**

允许测试：

```python
base
base + accel low-pass
base + output smoothing
```

必须同时报告：
- 补偿后误差
- 最优 `tau*`
- 是否只是延迟变大

- [ ] **Step 6: 提交**

```bash
git add captures/reports/algorithm_research/complementary_filter.md scripts/benchmark_algorithms.py
git commit -m "docs: freeze complementary filter baseline"
```

## Task 5C: Research and Freeze `Mahony`

**Files:**
- Modify: `scripts/benchmark_algorithms.py`
- Create: `captures/reports/algorithm_research/mahony.md`

- [ ] **Step 1: 调研 Mahony 官方/主流实现**

记录：
- `Kp / Ki` 语义
- 静止和动态下常见调参范围
- yaw 的已知边界

- [ ] **Step 2: 定义粗搜索网格**

```python
kp in [0.1, 0.2, 0.5, 1.0, 2.0]
ki in [0.0, 0.01, 0.02, 0.05, 0.1]
```

- [ ] **Step 3: 训练场景粗搜**

训练场景：
- `static_30s.csv`
- `roll_slow_30s.csv`
- `benchmark_pitch_slow_30s_20260405_181050.csv`
- `benchmark_yaw_step_stop_40s_20260405_181141.csv`

- [ ] **Step 4: 选 top-3 参数，再做局部细化**

- [ ] **Step 5: 冻结最佳参数并写报告**

- [ ] **Step 5.5: 允许测试常见增强**

只允许单独测试：

```python
base
base + accel low-pass
base + static-only stronger bias update
base + adaptive accel gain
```

若增强只改善 `static` 但破坏 `yaw_step_stop`，不得进入冻结版本。

- [ ] **Step 6: 提交**

```bash
git add captures/reports/algorithm_research/mahony.md scripts/benchmark_algorithms.py
git commit -m "docs: freeze mahony parameters"
```

## Task 5D: Research and Freeze `Madgwick`

**Files:**
- Modify: `scripts/benchmark_algorithms.py`
- Create: `captures/reports/algorithm_research/madgwick.md`

- [ ] **Step 1: 调研 Madgwick 官方/主流实现**

记录：
- `beta` 的物理意义和常见数量级
- 6D 场景里的优点和缺点
- 对动态动作的常见表现

- [ ] **Step 2: 定义粗搜索范围**

```python
beta in [0.005, 0.01, 0.02, 0.05, 0.1, 0.2]
```

- [ ] **Step 3: 训练场景粗搜**

- [ ] **Step 4: 选 top-3 参数，再做局部细化**

- [ ] **Step 5: 冻结最佳参数并写报告**

- [ ] **Step 5.5: 允许测试常见增强**

只允许单独测试：

```python
base
base + accel low-pass
base + output smoothing
```

不允许同时叠加多个增强后直接与基础版比较。

- [ ] **Step 6: 提交**

```bash
git add captures/reports/algorithm_research/madgwick.md scripts/benchmark_algorithms.py
git commit -m "docs: freeze madgwick parameters"
```

## Task 5E: Research and Freeze `VQF`

**Files:**
- Modify: `scripts/benchmark_algorithms.py`
- Create: `captures/reports/algorithm_research/vqf.md`

- [ ] **Step 1: 调研官方 VQF**

参考：
- 本地 `_research/vqf`
- `pyvqf.py`
- 官方文档和参数注释

必须记录：
- `tauAcc`
- bias 估计相关参数
- 6D 下 yaw 的已知边界

- [ ] **Step 2: 确认依赖路径**

若 Python 环境没有现成 `vqf` 包，则：
- 优先尝试使用本地 `_research/vqf` 纯 Python 实现
- 若仍不可行，再决定是否 vendor 最小所需实现

- [ ] **Step 3: 定义粗搜索范围**

第一轮先只调：

```python
tauAcc in [0.5, 1.0, 2.0, 3.0, 5.0]
```

第二轮再考虑 bias 相关参数。

- [ ] **Step 4: 在训练场景粗搜**

- [ ] **Step 5: 若 VQF 成为 top candidate，再做第二层 bias 参数细化**

- [ ] **Step 6: 冻结最佳参数并写报告**

- [ ] **Step 6.5: 单独测试“风格增强层”**

只在 VQF 已经成为强候选时，才允许额外测试：

```python
base
base + output smoothing
base + limited accel low-pass
```

并且必须回答：
- 这是更像 IM948，还是只是更慢？
- 对 `yaw_step_stop` 是否真的改善？

- [ ] **Step 7: 提交**

```bash
git add captures/reports/algorithm_research/vqf.md scripts/benchmark_algorithms.py
git commit -m "docs: freeze vqf parameters"
```

## Task 6: Add the Fixed Delay and Fixed Frame Calibration Loop

**Files:**
- Modify: `scripts/benchmark_align.py`
- Modify: `scripts/benchmark_replay.py`

- [ ] **Step 1: 实现第一版 `tau*` 搜索**

搜索范围建议先用：

```python
range(-50000, 50001, 1000)  # us
```

评分目标先用：
- quaternion mean error

- [ ] **Step 2: 实现固定 `q_align` 第一版求解**

第一版允许：
- 用静态段和缓慢倾斜段估计一个固定旋转

约束：
- 一旦估出 `q_align`，该算法在全部场景中必须固定使用
- 第一版不要求 yaw 绝对对齐，只要求稳定吸收 `roll/pitch` 与固定安装差异

- [ ] **Step 2.5: 增加 `q_align <-> tau*` 交替校准**

最少执行两轮：

1. 粗估 `q_align`
2. 搜索 `tau*`
3. 用 `tau*` 重新估 `q_align`
4. 比较两轮结果是否收敛

若未收敛，报告为“alignment unstable”，不进入最终排名

- [ ] **Step 2.6: 增加片段级固定 yaw offset**

针对：
- `yaw_step_stop`
- `yaw_sine`
- `yaw_360_slow`

规则：
- 每个片段开始时估一个常数 yaw offset
- 该 offset 在片段内固定
- 不允许逐帧刷新

- [ ] **Step 3: 输出两组结果**

必须同时输出：
- 未补偿延迟/对齐前误差
- 补偿后误差

这样才能知道提升到底来自哪里

- [ ] **Step 4: 跑真实数据验证 `roll/pitch` 符号反向问题是否被吸收**

重点场景：
- `roll_slow_30s.csv`
- `benchmark_pitch_slow_30s_20260405_181050.csv`

- [ ] **Step 5: 提交本任务**

```bash
git add scripts/benchmark_align.py scripts/benchmark_replay.py
git commit -m "feat: add fixed delay and rigid frame calibration"
```

## Task 7: Define the Official Scoreboard

**Files:**
- Create: `scripts/benchmark_report.py`
- Modify: `scripts/benchmark_replay.py`

- [ ] **Step 1: 固化三张榜单**

输出：

```text
overall_ranking
yaw_ranking
low_latency_ranking
```

- [ ] **Step 2: 固化加权总分**

默认权重：

```python
overall_score = (
    0.40 * quaternion_mean_error +
    0.10 * quaternion_p95_error +
    0.20 * yaw_step_stop_settling +
    0.15 * static_drift +
    0.15 * dynamic_peak_error
)
```

`abs_tau_ms` 不进入总榜，只进入低延迟榜和报告说明。

- [ ] **Step 3: 单独保留 yaw 专项**

只用：
- `yaw_step_stop`
- `yaw_sine`
- `static drift`

- [ ] **Step 4: 对每个场景输出明细**

至少包含：
- mean
- p95
- max
- tau
- notes

- [ ] **Step 5: 生成可读报告文件**

输出目录：

```text
captures/reports/
```

文件形态：

```text
captures/reports/<dataset>_<algorithm>.md
captures/reports/<dataset>_summary.md
```

- [ ] **Step 6: 提交本任务**

```bash
git add scripts/benchmark_report.py scripts/benchmark_replay.py
git commit -m "feat: add benchmark ranking and report output"
```

## Task 8: Run the First Full Benchmark Round

**Files:**
- No new source files required

- [ ] **Step 1: 锁定首批正式数据集**

本轮至少用：
- `captures/static_30s.csv`
- `captures/roll_slow_30s.csv`
- `captures/benchmark_pitch_slow_30s_20260405_181050.csv`
- `captures/benchmark_yaw_step_stop_40s_20260405_181141.csv`
- `captures/benchmark_yaw_sine_30s_20260405_181239.csv`
- `captures/benchmark_mixed_natural_60s_20260405_181356.csv`
- 若补采成功，再加入：
  - `captures/benchmark_fast_roll_180deg_*.csv`
  - `captures/benchmark_yaw_360_slow_*.csv`

- [ ] **Step 1.5: 建立 canonical dataset manifest**

新增一个清单文件，例如：

```text
captures/dataset_manifest.json
```

内容至少包含：

```json
{
  "static_30s": "captures/static_30s.csv",
  "roll_slow_30s": "captures/roll_slow_30s.csv",
  "pitch_slow_30s": "captures/benchmark_pitch_slow_30s_20260405_181050.csv"
}
```

作用：
- 统一当前历史文件与未来规范命名文件
- 避免 replay 脚本直接依赖文件名模式

- [ ] **Step 2: 跑基线算法**

顺序：
1. `integrator_bias`
2. `Mahony`
3. `Madgwick`
4. `VQF`

前提：
- 每个算法必须已经完成对应的 research + freeze 阶段
- 不允许把“未冻结参数的算法”直接放进最终总榜

- [ ] **Step 3: 先找“最像的算法族”**

输出结论必须分三类：
- 数据链结论
- 固定差异结论
- 算法结论

- [ ] **Step 3.5: 先做 benchmark 合理性复核**

如果出现以下情况，必须停止总榜汇总并先向用户报告：

- top-1 算法在多数关键场景都不合理
- `tau*` 或 `q_align` 明显不稳定
- 增强版本全面依赖高延迟来取胜

- [ ] **Step 4: 只在最像的 1-2 个算法上做参数细化**

不要一开始对所有算法做重度搜索，避免浪费时间

- [ ] **Step 5: 提交报告**

```bash
git add captures/reports/
git commit -m "docs: add first benchmark round results"
```

## Task 9: Decide the Best Candidate and Re-Enter Embedded Work

**Files:**
- No immediate code change required

- [ ] **Step 1: 用 scoreboard 选出一个默认候选**

必须回答：
- 谁 overall 最像 IM948
- 谁 yaw 最像 IM948
- 谁延迟最低

- [ ] **Step 2: 如果 overall 和 yaw 冠军不同，明确权衡**

输出要明确：
- 若目标偏姿态稳定，选谁
- 若目标偏 yaw 体验，选谁

- [ ] **Step 3: 准备下一轮嵌入式实现计划**

只有当离线 benchmark 结论稳定后，再回到板端做实时实现

---

## Plan Coverage Check

- 采集链：已在当前工作区完成，计划中只引用其输出，不重复设计
- preprocessing：已覆盖时间质量检查、固定延迟、固定刚体对齐、四元数 hygiene
- metrics：已覆盖主指标、次指标、Yaw 专项和总榜
- candidate algorithms：已覆盖 VQF / Mahony / Madgwick / 基线积分
- iterative workflow：已覆盖从 first-pass 到参数细化再到报告输出的完整闭环

## Notes for Execution

- 所有算法比较必须先过 dataset QA 硬门槛
- 固定延迟 `tau*` 和固定对齐 `q_align` 一旦估出必须冻结
- 不允许在每个场景单独重调时间偏移或坐标映射
- 若出现连续 3 次以上“算法都不行”的情况，先回看 benchmark 设计文档，不要直接上黑盒模型
