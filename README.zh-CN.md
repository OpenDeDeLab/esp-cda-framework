# ESP-IDF CDA 模板

[English](./README.md) | 简体中文

这是一个面向 ESP-IDF 项目的 Component-Driven Architecture（CDA）模板。

当前模板已经在以下组合上完成验证：

- ESP-IDF v5.4.2
- ESP32
- ESP32-C3
- ESP32-S3

本仓库是一个可复用模板，不是绑定某块固定板卡或某条固定产品线的成品项目。它当前提供：

- 一套清晰的 `driver -> HAL -> feature/service -> coordinator` 分层结构
- 一个可运行的按钮 / LED / 蜂鸣器示例链路
- 一条在 Linux Host 上验证业务逻辑和状态机的 Mock 测试路径
- 一组统一的 ESP-IDF 与 Host Mock 工作流脚本封装

## 前置要求

- ESP-IDF v5.4+
- Ruby（Host Mock 测试依赖 CMock，需要 Ruby）

仓库内已经提供会自动尝试发现本机常见 ESP-IDF 安装路径的脚本封装：

- `./scripts/idf.sh`
- `./scripts/with-idf.sh`

## 快速开始

```bash
# 1. 初始化项目
./init_project.sh

# 2. 设置目标芯片
./scripts/idf.sh set-target esp32c2  # 或 esp32、esp32s3 等

# 3. 编译并烧录
./scripts/idf.sh build
./scripts/idf.sh -p /dev/ttyUSB0 flash monitor
```

如果你需要在 ESP-IDF 环境中执行任意命令，可以使用：

```bash
./scripts/with-idf.sh <command> [args...]
```

## Host Mock 测试（POC）

Linux Host 测试子工程位于 `tests/host_poc`，使用 Unity + CMock（`idf_component_mock`）。

```bash
# 运行 Host 侧 Mock 测试（无需开发板）
bash scripts/test_host_poc.sh
```

手动运行方式：

```bash
cd tests/host_poc
../../scripts/with-idf.sh idf.py -B build-linux --preview set-target linux
../../scripts/with-idf.sh idf.py -B build-linux --preview build
printf '*\n' | ./build-linux/host_poc.elf
```

脚本自检：

```bash
bash tests/scripts/test_script_wrappers.sh
```

## 当前范围

当前已经存在的内容：

- `main/` 负责启动 NVS、创建共享 FreeRTOS 资源并拉起 `app_coordinator`
- `app_coordinator` 负责把按钮事件分发给 feature 命令
- `feature_button_led_controller` 实现了一个小型的按钮驱动 LED/蜂鸣器状态机
- `feature_feedback_manager` + `feedback_policy` 实现了反馈策略映射
- `tests/host_poc` 在 Linux Host 上验证可 mock 的业务逻辑

当前还不存在的内容：

- 某个具体产品专用的板级定义
- 完整的生产级 `service_*` 服务栈
- 固定的硬件 smoke-test 应用
- 产品专用流程，例如工厂校准或专用调试面板

## 架构

```
┌─────────────────────────────────────────┐
│           Coordinator Layer             │  ← 状态机、消息分发
│         (app_coordinator)               │
├─────────────────────────────────────────┤
│            Feature Layer                │  ← 业务逻辑
│     (feature_feedback_manager, ...)     │
├─────────────────────────────────────────┤
│            Service Layer                │  ← 通用服务（WiFi、MQTT 等）
│        (service_*, optional)            │
├─────────────────────────────────────────┤
│             HAL Layer                   │  ← 硬件抽象
│          (hal_interface)                │
├─────────────────────────────────────────┤
│            Driver Layer                 │  ← 硬件驱动
│      (driver_buzzer, driver_*)          │
└─────────────────────────────────────────┘
```

## 分层规则

| 层级 | 可以调用 | 不应调用 |
|------|----------|----------|
| Coordinator | Feature、Service、HAL | Driver |
| Feature | HAL、Service | Driver、其他 Feature |
| Service | HAL | Feature、Driver |
| HAL | Driver | - |
| Driver | ESP-IDF only | - |

## 项目结构

```
├── main/                    # 入口
├── components/
│   ├── app_coordinator/     # 主状态机
│   ├── common_data_types/   # 共享类型与命令
│   ├── hal_interface/       # HAL 接口定义
│   ├── hal_esp32/           # 真机 HAL 实现
│   ├── hal_mock/            # 用于测试的 Mock HAL
│   ├── driver_button/       # 按键驱动示例
│   ├── driver_led/          # LED 驱动示例
│   ├── driver_buzzer/       # 蜂鸣器驱动示例
│   ├── feature_feedback_manager/  # 反馈 feature 示例
│   ├── feedback_policy/     # 可 mock 的反馈策略
│   └── feature_button_led_controller/  # 可 mock 的按键/LED 控制器
├── docs/
│   └── development-guide.md # 详细开发手册
├── scripts/                 # ESP-IDF 与测试工作流脚本
└── tests/host_poc/          # Linux Host 侧 Mock 测试工程
```

## 新增硬件

1. 创建 `components/driver_<name>/`
2. 在 `hal_interface.h` 中增加 HAL 抽象接口
3. 在 `hal_esp32.c` 和 `hal_mock.c` 中实现
4. 如果需要业务逻辑，则新增 Feature 或 Service 组件
5. 如果该行为应该脱离硬件进行验证，则补充 Host Mock seam

## 新增命令

1. 在 `common_data_types.h` 中新增枚举
2. 在 `app_coordinator.c` 中处理
3. 如果逻辑具有较高频率或更强实时性，优先拆为独立任务，不要直接塞进 coordinator 主循环

更多当前架构、流程与验证约束，请参考 `docs/development-guide.md` 和 `AGENTS.md`。
