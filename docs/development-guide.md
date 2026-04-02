# ESP-IDF CDA Template 开发手册（含 Host Mock 与验证流程）

本手册面向本仓库的日常开发、重构与测试协作，目标是：

- 让业务逻辑和硬件实现解耦，支持并行开发
- 让问题尽量在烧录前暴露（Host Mock）
- 让硬件行为在真机上可验证（Driver/HAL 测试）

本仓库当前是一个 **ESP-IDF CDA 模板工程**，不是绑定某块固定板卡的正式产品工程。

因此，本手册默认只描述：

- 当前仓库真实存在的入口、组件、脚本与验证路径
- 可长期复用的分层与协作原则
- 面向未来检测类、监测类设备项目的通用扩展方向

默认不在这里写死不存在的板级事实、固定串口、固定 smoke 工程或产品特定交互。

---

## 零、默认脚本入口

优先使用仓库内脚本，而不是直接假定本机环境已经手动配置好。

常用入口：

- `./scripts/idf.sh`
  - 标准 ESP-IDF 命令入口
- `./scripts/with-idf.sh <command> [args...]`
  - 需要先加载 ESP-IDF 环境再执行任意命令时使用
- `bash scripts/test_host_poc.sh`
  - Host Mock 构建与执行入口
- `bash tests/scripts/test_script_wrappers.sh`
  - 脚本包装器最小回归检查

常用命令：

```bash
./scripts/idf.sh set-target esp32c2
./scripts/idf.sh menuconfig
./scripts/idf.sh build
./scripts/idf.sh -p <PORT> flash monitor
bash scripts/test_host_poc.sh
```

---

## 一、架构总览

本项目采用 CDA（Component-Driven Architecture）分层：

```
┌─────────────────────────────────────────┐
│           Coordinator 层                 │  ← 状态机、消息分发
│         (app_coordinator)               │
├─────────────────────────────────────────┤
│            Feature 层                    │  ← 业务逻辑（可在 Host 侧高覆盖）
│   (feature_feedback_manager, feature_*) │
├─────────────────────────────────────────┤
│            Service 层                    │  ← 通用服务（网络/存储/协议）
│         (service_*, optional)           │
├─────────────────────────────────────────┤
│             HAL 层                       │  ← 统一硬件抽象
│   (hal_interface + hal_esp32/hal_mock)  │
├─────────────────────────────────────────┤
│            Driver 层                     │  ← 直接操作寄存器/外设
│      (driver_button, driver_led, ...)   │
└─────────────────────────────────────────┘
```

核心原则：

- 上层只依赖下层，禁止反向依赖
- 业务逻辑不直接 include 底层硬件头文件
- 硬件访问统一经 HAL 或 Port 接口
- 组件间通信优先走消息（`app_message_t` + 队列）
- 高于普通业务调度频率的逻辑，优先拆成独立 loop / task，而不是硬塞进 coordinator

---

## 二、目录与职责速查

常见目录：

```text
components/
├── app_coordinator/                 # 协调器与状态机
├── common_data_types/               # 命令、消息、通用类型
├── hal_interface/                   # HAL 接口声明与配置入口
├── hal_esp32/                       # 真机 HAL 实现
├── hal_mock/                        # Mock HAL 实现（Host）
├── driver_button/                   # 按键驱动（真机）
├── driver_led/                      # LED 驱动（真机）
├── feedback_policy/                 # 纯策略逻辑（可 mock 端口）
└── feature_button_led_controller/   # 复杂控制逻辑（可 mock 端口）

scripts/                             # 构建 / 环境 / 测试脚本
tests/host_poc/                      # Host Mock 测试子工程
tests/scripts/                       # 脚本级最小回归检查
```

职责边界：

- `driver_*`：只做硬件控制，不放业务决策
- `hal_*`：把硬件细节收敛为统一接口
- `feature_*`：状态机、策略、规则、容错
- `service_*`：未来网络、存储、协议、上报等通用服务
- `app_coordinator`：跨 feature / service 协同与消息编排

---

## 三、新增硬件与业务的标准流程

### 1. 新增硬件（Driver → HAL）

步骤：

1. 创建 `components/driver_<name>/`
2. 在 `hal_interface.h` 声明抽象接口
3. 在 `hal_esp32.c` 接真实驱动
4. 在 `hal_mock.c` 给出 Host 假实现

检查点：

- [ ] Driver 不包含业务逻辑
- [ ] HAL 接口命名清晰、参数稳定
- [ ] mock 路径能编译（Host）
- [ ] 真机路径能编译（ESP 目标）

### 2. 新增业务逻辑（Feature）

步骤：

1. 在 `feature_*` 组件中实现纯决策逻辑
2. 仅通过 HAL/Port 接口调用硬件动作
3. 必要时通过 `app_message_t` 通知 Coordinator
4. 优先先写 Host Mock 用例，再补实现（TDD）

### 3. 新增未来业务域时的默认拆分方式

如果未来模板演进到检测类、监测类设备项目，优先按职责拆：

- 采集类：传感器读取、时间戳、latest cache
- 检测类：阈值、规则、事件产生
- 告警类：蜂鸣、灯光、状态提示、上报触发
- 服务类：存储、联网、协议、OTA、配置
- 协调类：跨模块编排与生命周期

不要让采集、检测、联网、低功耗逻辑直接纠缠在一个 feature 或 coordinator 主循环里。

---

## 四、分层测试策略（重点）

不要把所有测试都压到真机。推荐三层并行：

### 层 A：Host Mock 单元测试（毫秒级反馈）

目标：

- 覆盖 Feature/Policy 的决策与状态机
- 覆盖错误注入（失败返回、边界输入）
- 快速回归，支持 AI/CI 闭环
- 为未来 `service_*` 和检测逻辑提供早期验证路径

不负责：

- 真实 GPIO 电平与时序
- ISR/中断电气细节
- 板级噪声、供电、接线问题

### 层 B：真机 Driver/HAL 单元测试

目标：

- 验证 GPIO 输出、按键事件、去抖、时序
- 验证 driver 与 HAL 在真实板卡上行为一致

### 层 C：系统级 HIL（硬件在环）

目标：

- 验证并发负载、任务调度、外设互相影响
- 验证长稳、极端环境、电气行为

结论：

- Host Mock 不是替代真机，而是把问题前移
- 真机测试不是替代 Mock，而是验证物理现实

---

## 五、Host Mock 方法（Unity + CMock）实操

本仓库已按 ESP-IDF 官方推荐方式落地：

- 使用 `idf_component_mock`
- 使用 `mock/mock_config.yaml`
- 使用 Linux Host target
- 默认入口是 `bash scripts/test_host_poc.sh`

### 0. 先定义“可 mock 边界”

原则：mock 的是“硬件边界接口”，不是业务逻辑本体。

示例 1（feedback_policy）：

- 被测逻辑：`feedback_policy_show()`
- 被 mock 接口：`feedback_hal_buzzer_beep()`

示例 2（button_led_controller）：

- 被测逻辑：`feature_button_led_controller_*()`
- 被 mock 接口：`feature_button_led_port_set_led()` / `feature_button_led_port_beep()`

说明：

- 当前 `tests/host_poc` 主要 mock 的是 feature / policy 的私有 port seam
- `hal_mock` 仍然是仓库内保留的替身实现，但当前 Host POC 并不是直接把整层 HAL 替换进去
- 这意味着当前模板更鼓励“把可测边界下沉到业务组件附近”，而不是只做整层替身

### 1. 编写 Port/HAL 头文件（被 mock 对象）

示例文件：

- `components/feedback_policy/private_include/feedback_hal.h`
- `components/feature_button_led_controller/private_include/feature_button_led_port.h`

### 2. 在被测组件中只调用 Port/HAL

示例：

- `feedback_policy.c` 只依赖 `feedback_hal.h`
- `feature_button_led_controller.c` 只依赖 `feature_button_led_port.h`

### 3. 创建 mock 组件

目录示例：

```text
tests/host_poc/components/mocked_xxx/
├── CMakeLists.txt
└── mock/mock_config.yaml
```

`CMakeLists.txt` 示例（本仓库同款）：

```cmake
idf_component_get_property(controller_dir feature_button_led_controller COMPONENT_DIR)

idf_component_mock(
    INCLUDE_DIRS "${controller_dir}/private_include"
    REQUIRES freertos
    MOCK_HEADER_FILES "${controller_dir}/private_include/feature_button_led_port.h"
)
```

`mock/mock_config.yaml` 最小示例：

```yaml
:cmock:
  :plugins:
    - expect
    - expect_any_args
```

### 4. 把被测组件加入 Host 工程

`tests/host_poc/CMakeLists.txt` 关键项：

- `set(COMPONENTS main)`（Host 推荐做法）
- `EXTRA_COMPONENT_DIRS` 指向被测业务组件目录

### 5. 在测试代码中断言 mock 调用

典型断言：

- `xxx_ExpectAndReturn(...)`
- 校验参数、调用顺序、错误透传

### 6. 运行测试

推荐一键脚本：

```bash
bash scripts/test_host_poc.sh
```

手动方式：

```bash
cd tests/host_poc
../../scripts/with-idf.sh idf.py -B build-linux --preview set-target linux
../../scripts/with-idf.sh idf.py -B build-linux --preview build
printf '*\n' | ./build-linux/host_poc.elf
```

---

## 六、本仓库当前 mock 了什么、测了什么

### A. 实际 mock 对象

1. `feedback_hal_buzzer_beep(...)`
2. `feature_button_led_port_set_led(...)`
3. `feature_button_led_port_beep(...)`

说明：

- 这些函数由 CMock 自动生成 `Mock*.c/.h`
- 测试中通过 `ExpectAndReturn` 控制其返回值

### B. 当前测试覆盖的行为

`tests/host_poc/main/test_app_main.c` 当前包含 8 条用例：

1. `success feedback triggers one beep`
2. `warning feedback triggers two beeps`
3. `error feedback propagates HAL failure`
4. `invalid feedback type is rejected`
5. `single click arms indicator and beeps once`
6. `double click enables heartbeat blinking sequence`
7. `long press enters panic blink then recovers`
8. `invalid command is rejected by controller`

### C. 当前明确不覆盖（应放真机）

1. 真实 GPIO 电平与硬件时序
2. 按钮中断/去抖等驱动细节
3. 整机任务调度 + 外设电气行为

---

## 七、真机单元测试建议（Driver/HAL）

推荐将 driver 的真机验证独立成测试组件（或 test app）：

目标：

- 输入触发是否可靠（单击、双击、长按）
- LED 输出电平和响应是否正确
- 长时间运行是否有漏事件/异常复位

建议最小清单：

- [ ] `driver_led_init/set/toggle/deinit` 全路径测试
- [ ] `driver_button_init/deinit` 与回调触发测试
- [ ] 去抖参数在不同按键频率下表现
- [ ] 异常输入（重复 init、空指针、非法 GPIO）

执行方式：

- `./scripts/idf.sh build`
- `./scripts/idf.sh -p <PORT> flash monitor`
- 通过串口 Unity 菜单运行目标用例（`*` 运行全部）

注意：

- 当前模板仓库没有默认的专用 smoke 工程
- 如果未来新增 bring-up / HIL / smoke app，应把共享逻辑尽量沉到 `components/`，不要把一次性验证代码直接写成长期业务实现

---

## 八、Kconfig 配置（按钮/LED/蜂鸣器）

为避免改源码，`hal_esp32` 已支持 Kconfig 配置：

配置入口：

```bash
./scripts/idf.sh menuconfig
```

路径：

- `Component config` → `HAL ESP32 Pin Configuration`

关键项：

- `HAL_ESP32_BUZZER_GPIO`
- `HAL_ESP32_BUZZER_FREQ_HZ`
- `HAL_ESP32_LED_GPIO`
- `HAL_ESP32_LED_ACTIVE_HIGH`
- `HAL_ESP32_BUTTON_GPIO`
- `HAL_ESP32_BUTTON_ACTIVE_LEVEL`

---

## 九、团队并行协作建议（A/B 分工）

推荐分工：

- A（逻辑负责人）：Feature/Policy + Host Mock + 回归用例
- B（硬件负责人）：Driver/HAL + 真机驱动测试 + 电气验证

协作关键：

1. 先冻结接口：`hal_interface.h` / `*_port.h`
2. 双门禁：
   - Host Mock 必须全绿
   - 真机构建与板级测试必须通过
3. 每次改接口必须同步更新：
   - 真实实现
   - mock 组件
   - 对应用例
4. PR 必须附两类证据：
   - Host 测试输出
   - 真机验证结果（日志或记录）

如果未来新增专用 smoke / bring-up 工程，推荐路径是：

- 先在共享组件里冻结接口
- 再在 smoke 入口验证板级行为
- 最后把正式语义收回 `main/`

不要把 smoke 代码原样复制进正式入口。

---

## 十、常见问题与排查

### 1. `unknown component` / 组件找不到

- 检查 `EXTRA_COMPONENT_DIRS` 路径是否存在
- 检查组件名是否与 `idf_component_register` 名一致

### 2. `Mockxxx.h` 生成失败

- 检查 `idf_component_mock` 的 `MOCK_HEADER_FILES` 路径
- 检查是否安装 Ruby（CMock 需要）
- 检查 `scripts/with-idf.sh` 是否能定位到本机 ESP-IDF 安装

### 3. Host 能过，真机失败

- 优先检查 GPIO/Kconfig 配置
- 再检查 Driver 实际行为（电平、时序、去抖）
- 最后检查并发时序问题（任务优先级/队列阻塞）

### 4. 真机能跑，Host 不过

- 通常是业务逻辑和 Port 调用契约不一致
- 检查 `ExpectAndReturn` 参数、调用顺序、返回值传播

### 5. `idf.py not found` / ESP-IDF 环境未生效

- 优先改用 `./scripts/idf.sh ...`
- 或显式使用 `./scripts/with-idf.sh <command>`
- 检查本机 ESP-IDF 是否位于常见路径（例如 `$HOME/esp/esp-idf`）

---

## 十一、命令速查

Host Mock：

```bash
bash scripts/test_host_poc.sh
```

脚本回归：

```bash
bash tests/scripts/test_script_wrappers.sh
```

主工程编译：

```bash
./scripts/idf.sh build
```

真机烧录：

```bash
./scripts/idf.sh -p <PORT> flash monitor
```

---

## 十二、提交前检查清单

- [ ] 代码遵守分层依赖
- [ ] 新增硬件接口已同步 HAL + mock
- [ ] Host Mock 测试通过
- [ ] 如果改了脚本，脚本回归检查通过
- [ ] 真机构建通过
- [ ] 文档已更新（接口、配置、测试方法）
