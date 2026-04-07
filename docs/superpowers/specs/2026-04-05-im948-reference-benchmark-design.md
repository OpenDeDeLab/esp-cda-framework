# IM948 Reference Benchmark Design

## Goal

建立一套完整的方法，用 `ICM42688` 的 6 轴原始工程量数据作为输入，以 `IM948` 的姿态输出作为参考，系统比较多种姿态算法与参数，找到**最接近 IM948 输出风格**的算法方案，并最终回落到 `esp-cda-framework` 中实时运行。

## Core Idea

这件事的本质不是“证明哪个算法最接近物理世界真值”，而是：

- 输入：`ICM42688 gyro + accel`
- 参考：`IM948 quaternion / euler`
- 目标：寻找一个 `f(ICM42688)`，使输出尽可能逼近 `IM948`

因此，`IM948` 在这里被视为：

- 稳定的参考输出
- teacher signal
- 模块级目标行为

而不是绝对 ground truth。

在 benchmark 语境里，`IM948` 被视为：

- reference / teacher signal
- 模块级目标行为
- 当前项目要逼近的姿态输出风格

这意味着：

- 允许存在固定安装误差、固定坐标系差异、固定延迟
- 不允许把这些固定差异当成“算法本身错误”
- 这些固定差异必须在 preprocessing 中先估计并冻结，再进入算法评分

## Scope

本设计覆盖：

- 双传感器同步采集方案
- 采集文件格式与命名规范
- 离线数据预处理
- 候选算法比较
- 指标设计
- 从离线结论回落到嵌入式实时实现的路径

本设计不覆盖：

- 位置/速度估计
- 地图或导航
- 磁力计融合
- 端到端机器学习黑盒模型作为第一阶段主方案

## Why This Is Worth Doing

当前你已经具备非常好的条件：

- `ICM42688` 和 `IM948` 固定在同一刚体上
- 两路数据可以同时采集
- `ICM42688` 更接近原始工程量
- `IM948` 提供稳定、已处理的姿态输出

这非常适合做：

- system identification
- teacher-student benchmark
- algorithm selection by data

## High-Level Workflow

```mermaid
flowchart LR
  A["Collect ICM42688 raw engineering data"] --> B["Collect IM948 quaternion/euler reference"]
  B --> C["Unify timestamps and coordinate frames"]
  C --> D["Replay candidate algorithms offline"]
  D --> E["Compare against IM948 with common metrics"]
  E --> F["Select best algorithm family and parameters"]
  F --> G["Deploy chosen algorithm back into ESP-CDA runtime"]
```

## Phase 1: Data Collection

### Signals to Record

#### ICM42688

必须记录：

- `timestamp_us`
- `gx, gy, gz`
- `ax, ay, az`

要求：

- `gyro` 单位最终可转换为 `rad/s`
- `acc` 单位最终为 `m/s²`

#### IM948

必须记录：

- `timestamp_us`
- `qw, qx, qy, qz`
- `roll, pitch, yaw`

建议同时记录：

- `gx, gy, gz`
- `ax, ay, az`

四元数是主参考，欧拉角仅作为辅助可视化。

### Sampling Rates

建议：

- `ICM42688`: `500 Hz`
- `IM948`: `250 Hz`

原因：

- `ICM42688` 高频采样保留更多动态细节
- `IM948` 250 Hz 已足够作为参考输出
- 后处理中可统一重采样到共同时间轴

### Scene Set

每种场景单独录一个文件，建议至少这些：

1. 静止 `30 s`
2. 绕 `X` 轴慢倾 `20 s`
3. 绕 `Y` 轴慢倾 `20 s`
4. 绕 `Z` 轴缓慢转向 `20 s`
5. 绕 `Z` 轴缓慢完整旋转 `360°`
6. 快速大角度翻转（例如 `90°` 或 `180°`）
7. 阶跃 / 轻微敲击 `10 s`
8. 混合自然动作 `60 s`

每段动作建议采用：

- 静止
- 动作
- 再静止

的结构，便于分离 bias、动态响应和收敛行为。

对于 `impact_small`，必须在 notes 或报告中额外记录：

- 峰值加速度模长
- 峰值角速度模长

否则不同 take 之间不可比。

### File Naming

建议命名模式：

```text
YYYYMMDD_<scene>_<take>.csv
```

例如：

```text
20260405_static_01.csv
20260405_tilt_x_01.csv
20260405_tilt_y_01.csv
20260405_turn_z_01.csv
20260405_impact_01.csv
20260405_mixed_01.csv
```

## Phase 2: Preprocessing

### Step 1: Timestamp Quality Check

首先检查：

- 平均采样间隔
- 抖动
- 是否有缺帧

如果采样间隔本身不稳定，后续算法比较会失真。

### Step 2: Time Alignment

由于两路数据频率不同，且模块内部可能有不同延迟，需要做：

- 固定延迟估计
- 重采样 / 插值到共同时间轴

统一后的比较时间轴，建议以 `IM948` 采样时刻为基准。

#### Delay Policy

对每一个候选算法，允许估计一个**常数时间延迟** `tau`：

- `tau` 代表 `ICM42688 -> algorithm output` 相对 `IM948 reference` 的固定时延
- `tau` 必须是**常数**
- `tau` 可在训练/校准数据上搜索
- 搜索出的 `tau*` 必须冻结后再用于该算法的全部验证场景

不允许：

- 每个场景单独重新调 `tau`
- 对时间轴做非线性漂移补偿
- 通过逐段手工平移来“对上”

这样做的目的是把“固定处理延迟”和“算法本体质量”分离开。

### Step 3: Coordinate Frame Alignment

需要先确认：

- `ICM42688` 传感器坐标系
- `IM948` 输出姿态对应坐标系

必要时做固定坐标变换，但必须保证右手系不被破坏。

#### Rigid Alignment Policy

由于两颗器件固定在同一刚体上，但安装方向、模块内部方向矩阵、欧拉角定义都可能不同，因此 benchmark 必须先估计一个**固定刚体变换**：

- `q_align`：把 `ICM` 算法输出姿态变换到 `IM948 reference frame` 的固定四元数

这一步用于吸收：

- `roll / pitch` 正负号相反
- `x / y / z` 轴交换
- 传感器安装旋转
- `IM948` 模块内部方向矩阵导致的固定姿态差异

这一步不用于吸收：

- 动态时变误差
- 延迟误差
- 场景相关误差

因此，坐标对齐策略是：

1. 先用 `six_faces + tilt_x + tilt_y + static` 数据估计固定对齐变换
2. 该变换一旦估出，就在后续全部 benchmark 数据中保持不变
3. 欧拉角比较必须基于对齐后的四元数再导出，而不是直接比较原始 `roll/pitch/yaw`

这意味着：

- 如果 `ICM42688` 和 `IM948` 的 `roll/pitch` 在原始输出里是相反的，这是**预期中的固定框架差异**
- 只要这种差异能被单一固定变换解释，就不应在算法评分里被额外惩罚

#### Yaw Alignment Limitation

必须明确：

- 仅用 `static + tilt_x + tilt_y (+ six_faces)` 这类重力主导数据，**无法唯一确定 yaw 绝对对齐**
- 因此 `q_align` 的求解，第一版只要求能稳定吸收 `roll/pitch` 对齐与固定安装旋转中的重力部分

这意味着 yaw 相关比较必须采用额外规则：

1. 仅在两路都从“同一静止起点”出发的片段里比较 yaw
2. 对每个片段允许估计一个**片段级常数 yaw offset**
3. 该 offset 在该片段内保持常数，不能每帧刷新

因此：

- `yaw_step_stop`
- `yaw_sine`
- `yaw_360_slow`

这些场景里的 yaw 比较，必须基于“固定延迟补偿 + 片段级固定 yaw offset”之后的结果来解读。

### Step 4: Quaternion Hygiene

四元数比较前，需要做：

- 符号连续化
- 参考系一致化

因为四元数 `q` 和 `-q` 表示同一姿态，不处理会导致误差计算跳变。

### Step 5: Sensor Error Preservation

`ICM42688` 和 `IM948` 各自都可能有：

- 固定 bias
- 固定尺度误差
- 固定姿态偏差

benchmark 的目标不是把这些误差“修到物理世界真值”，而是：

- 保留它们在 reference 中的体现
- 只把**固定框架差异**和**固定延迟**独立出去
- 让算法比较聚焦于“谁最像 IM948”

因此：

- 如果 `IM948` 长期带某个固定姿态偏差，而它在所有场景里是一致的，那么算法输出对齐后也应尽量保留这种风格
- 不应在 benchmark 阶段强行把所有姿态都归到实验室绝对坐标系，除非单独做“真值 benchmark”

### Step 6: Coupled Calibration Loop

`q_align` 与 `tau*` 不是彼此独立的：

- 错误的 `q_align` 会污染 `tau*`
- 错误的 `tau*` 会放大 `q_align` 的估计误差

因此第一版 preprocessing 至少要做一次交替校准：

1. 先用原始时间轴粗估 `q_align`
2. 再搜索固定延迟 `tau*`
3. 再基于 `tau*` 重新估计 `q_align`
4. 检查两轮之间是否已收敛

不要求一开始就做联合优化，但必须把这一步显式纳入实现流程。

## Phase 3: Candidate Algorithms

第一批候选算法建议：

1. 纯积分 + 静止 bias 校正
2. 互补滤波
3. Mahony
4. Madgwick
5. VQF

不建议第一阶段就直接上：

- 黑盒神经网络
- 大型 EKF/ESKF

因为第一阶段的目标是：

- 判断 `IM948` 更像哪一类算法风格
- 建立可解释的比较基线

## Phase 4: Metrics

### Evaluation Philosophy

评分体系必须分成三层：

1. **硬门槛**：数据本身是否健康
2. **核心指标**：姿态误差、延迟、收敛
3. **总分**：用于候选算法排序

这样可以避免：

- 一个总分掩盖严重的单项问题
- 因为坐标系或时间轴没对齐而误判算法

### Hard Gates

只有通过以下门槛的数据和算法结果，才进入正式评分：

1. `ICM` 采样频率达标
   - `capture_dt_us_mean` 接近 `2000 us`
   - 无明显缺帧
2. `IM948` reference 频率达标
   - 有效四元数更新时间接近目标值
3. `overrun = 0`
4. 固定坐标对齐已建立
5. 固定延迟 `tau*` 已冻结

若硬门槛不满足，该场景只记为“数据链问题”，不用于算法排名。

### Primary Metrics

优先比较四元数，而不是只比较欧拉角。

建议的核心指标：

- quaternion angle error
- `roll` RMSE
- `pitch` RMSE
- `yaw` RMSE

其中：

- 四元数误差是主指标
- `roll / pitch / yaw` 误差只在完成固定对齐与固定延迟补偿后计算

推荐至少输出：

- mean
- median
- p95
- max

而不是只给一个平均值

### Secondary Metrics

另外记录：

- 静止漂移速度
- 动作停止后的收敛时间
- 动态延迟
- 峰值削弱程度

建议展开成：

- 静止均值误差
- 静止标准差
- 静止漂移速度
- 停止后收敛时间
- 动态峰值误差
- 动态峰值时刻误差
- 最优固定延迟 `tau*`

### Why Quaternion First

四元数更适合做算法比较，因为：

- 没有欧拉角奇异性
- 不依赖角度定义细节
- 更适合统一误差度量

欧拉角只适合人眼查看。

### Delay-Aware Metrics

对每个算法，应同时报告：

- `tau*`：最优固定延迟
- delay-compensated quaternion error
- uncompensated quaternion error

这样可以区分：

- 算法本身姿态误差
- 算法只是慢了几毫秒

若某算法误差很小但 `tau*` 很大，则说明它更像“稳定但慢”的模块风格。

### Yaw-Specific Metrics

由于 `yaw` 在 6D 情况下天然更敏感，因此单独保留 `yaw` 专项指标：

- `yaw_step_stop` 场景停止后收敛时间
- `yaw_sine` 场景相位延迟
- 静止段 `yaw` 漂移速度

这组指标不应被 `roll/pitch` 的优秀表现掩盖。

### Recommended Scorecard

建议同时输出三张榜单：

1. **总榜**
   - 用于选“整体最像 IM948”的算法
2. **Yaw 专项榜**
   - 用于解决 `yaw` 体验问题
3. **低延迟榜**
   - 用于选“尽量跟手”的算法

建议默认总榜加权如下：

- 40% quaternion mean error
- 10% quaternion p95 error
- 20% `yaw_step_stop` settling time
- 15% static drift
- 15% dynamic peak error

若项目目标后续明确偏向 `yaw`，则可提高 `yaw_step_stop` 和 `yaw_sine` 相关权重。

注意：

- `|tau*|` **不进入总榜**
- `tau*` 只作为低延迟榜和算法风格标签输出

## Phase 5: Parameter Search

每类算法都应单独调参：

### Mahony

- `Kp`
- `Ki`

### Madgwick

- `beta`

### VQF

- `tauAcc`
- bias 相关参数（在有必要时）

参数搜索建议先用：

- 粗网格搜索
- 再局部细化

## Phase 6: If Classical Algorithms Are Not Enough

如果第一批算法都不够接近 `IM948`，再按顺序加复杂度：

1. 固定偏置 / 比例补偿
2. 条件滤波（静止 / 动态两套参数）
3. bias 冻结或静止强化收敛策略
4. 小型残差模型

只有当前三层都不够时，才考虑学习型模型。

## Expected Form of the Final Answer

这个项目最终最可能得到的不是“某个神秘黑盒”，而是类似：

```text
IM948-like orientation
≈ algorithm(ICM gyro+acc)
+ fixed frame alignment
+ calibrated gain/bias
+ optional conditional bias strategy
+ optional display/output smoothing
```

换句话说：

- 核心姿态骨架来自经典 6D 算法
- IM948 风格来自校准、延迟和策略层

## Deliverables

第一阶段应产出：

1. 统一的双传感器采集格式
2. 可重复的数据集
3. 离线 benchmark 脚本
4. 每种候选算法的误差报告
5. 一个最接近 IM948 的候选方案

第二阶段再产出：

6. 回落到 `esp-cda-framework` 的实时实现

## Benchmark Interpretation Rules

在最终报告中，必须明确区分以下几类结论：

1. **数据链结论**
   - 采样频率
   - overrun
   - 丢帧
   - reference 是否稳定
2. **固定差异结论**
   - 坐标系差异
   - 安装差异
   - 固定延迟
3. **算法结论**
   - 四元数误差
   - `roll/pitch/yaw` 风格匹配程度
   - 停止后收敛

禁止把这三类问题混为同一个“算法好坏”结论。

## Recommended Next Step

下一步最值得做的，不是立刻选算法，而是先把：

- 采集格式
- 数据集场景
- 离线 benchmark pipeline

这三样固定下来。
