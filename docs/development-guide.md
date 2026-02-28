# ESP32-C2 项目开发手册

本手册帮助开发者在现有架构下快速完成需求开发。

---

## 一、架构概览

本项目采用 **CDA（Component-Driven Architecture）四层架构**：

```
┌─────────────────────────────────────────┐
│           Coordinator 层                 │  ← 状态机、消息分发
│         (app_coordinator)               │
├─────────────────────────────────────────┤
│            Feature 层                    │  ← 业务逻辑
│  (feature_battery_monitor, feature_*)   │
├─────────────────────────────────────────┤
│            Service 层                    │  ← 通用服务
│  (service_wifi_manager, service_mqtt)   │
├─────────────────────────────────────────┤
│             HAL 层                       │  ← 硬件抽象
│        (hal_interface)                  │
├─────────────────────────────────────────┤
│            Driver 层                     │  ← 硬件驱动
│  (driver_buzzer, driver_ws2812, ...)    │
└─────────────────────────────────────────┘
```

**核心原则：**
- 上层只能调用下层，禁止反向依赖
- 组件间通过消息队列（`app_message_t`）通信
- 硬件操作必须通过 HAL 层

---

## 二、新增硬件（3步流程）

当需要添加新硬件（如温度传感器、新型LED等）时：

### 步骤 1：创建 Driver 组件

```
components/driver_<硬件名>/
├── CMakeLists.txt
├── include/driver_<硬件名>.h
└── driver_<硬件名>.c
```

**示例 - 新增温度传感器：**

```c
// driver_temp_sensor.h
esp_err_t driver_temp_sensor_init(uint8_t i2c_addr);
esp_err_t driver_temp_sensor_read(float *temperature);
```

### 步骤 2：扩展 HAL 接口

在 `hal_interface.h` 添加抽象接口：

```c
// 温度传感器 HAL
esp_err_t hal_temp_init(void);
esp_err_t hal_temp_read(float *temperature);
```

同时更新：
- `hal_esp32.c` - 调用真实驱动
- `hal_mock.c` - 返回模拟数据

### 步骤 3：创建 Feature 组件（如需业务逻辑）

```c
// feature_temp_monitor.c
// 监控温度，超阈值发送 CMD_TEMP_WARNING 到队列
```

**检查清单：**
- [ ] Driver 层只做硬件操作，无业务逻辑
- [ ] HAL 接口已添加 Mock 实现
- [ ] Feature 通过消息队列通知 Coordinator

---

## 三、新增业务逻辑（联动多硬件）

当需要实现跨硬件的业务逻辑（如"传感器超阈值 → LED闪烁 + 蜂鸣器报警"）时：

### 方式一：在 Feature 层实现（推荐）

创建新的 Feature 组件处理业务逻辑：

```c
// feature_alert_manager.c
#include "hal_interface.h"
#include "common_data_types.h"

static QueueHandle_t s_queue;

// 初始化时保存队列引用
esp_err_t feature_alert_manager_init(QueueHandle_t queue, EventGroupHandle_t events) {
    s_queue = queue;
    return ESP_OK;
}

// 处理传感器数据，触发报警
void feature_alert_manager_check(int16_t sensor_value) {
    if (sensor_value > THRESHOLD) {
        hal_led_set_color(255, 0, 0);      // 红色
        hal_buzzer_beep(3, 200, 100);      // 3声报警

        // 通知 Coordinator
        app_message_t msg = { .command = CMD_SENSOR_ALERT };
        xQueueSend(s_queue, &msg, 0);
    }
}
```

### 方式二：在 Coordinator 状态机中处理

适用于需要协调多个 Feature 的场景：

```c
// app_coordinator.c 的消息处理
case CMD_LIS2DH12_DATA_READY:
    if (msg.lis2dh12_data.z > 1500) {
        feature_feedback_show(FEEDBACK_WARNING);
        // 可调用其他 Feature
    }
    break;
```

**选择原则：**

| 场景 | 推荐方式 |
|------|----------|
| 单一硬件触发简单响应 | Feature 层 |
| 需要状态判断/多Feature协调 | Coordinator |

---

## 四、新增命令/消息类型

当业务需要新的事件通知时：

### 步骤 1：在 common_data_types.h 添加命令

```c
// common_data_types.h
typedef enum {
    // ... 现有命令 ...

    // --- 新增：温度监控相关命令 ---
    CMD_TEMP_UPDATE,          // 温度更新
    CMD_TEMP_HIGH_WARNING,    // 温度过高警告
} app_command_t;
```

### 步骤 2：扩展消息结构（如需携带数据）

```c
// common_data_types.h
typedef struct {
    app_command_t command;
    int           value;
    // ... 现有字段 ...

    float temp_data;          // 新增：温度数据
} app_message_t;
```

### 步骤 3：在 Coordinator 处理新命令

```c
// app_coordinator.c
case CMD_TEMP_HIGH_WARNING:
    ESP_LOGW(TAG, "Temperature warning: %.1f°C", msg.temp_data);
    feature_feedback_show(FEEDBACK_WARNING);
    break;
```

### 步骤 4：（可选）添加事件位

```c
// common_data_types.h
#define TEMP_MONITOR_READY_BIT          (1 << 12)
#define TEMP_MONITOR_READY_TO_SLEEP_BIT (1 << 13)
```

**命名规范：**
- 命令：`CMD_<模块>_<动作>`
- 事件位：`<模块>_<状态>_BIT`

---

## 五、新增 Service 组件

当需要添加通用服务（如新的云平台对接、OTA升级等）时：

### 目录结构

```
components/service_<服务名>/
├── CMakeLists.txt
├── include/service_<服务名>.h
└── service_<服务名>.c
```

### 关键原则

**Service 层禁止依赖 Feature 层**，数据通过回调获取：

```c
// service_cloud_client.h
typedef esp_err_t (*cloud_data_provider_t)(cloud_data_t *data);

esp_err_t service_cloud_client_init(QueueHandle_t queue);
esp_err_t service_cloud_client_register_provider(cloud_data_provider_t provider);
esp_err_t service_cloud_client_start(void);
```

### 在 Coordinator 中注册

```c
// app_coordinator.c
static esp_err_t cloud_data_provider(cloud_data_t *data) {
    // 从各 Feature 收集数据
    data->battery = feature_battery_monitor_get_level();
    data->temp = feature_temp_monitor_get_value();
    return ESP_OK;
}

void app_coordinator_init(void) {
    service_cloud_client_init(s_queue);
    service_cloud_client_register_provider(cloud_data_provider);
}
```

**依赖方向：**
```
Coordinator → Service（调用）
Coordinator → Feature（调用）
Service ← Coordinator（回调注入数据）
```

---

## 六、快速参考表

### 需求类型速查

| 我要做什么 | 修改哪些文件 | 参考章节 |
|-----------|-------------|---------|
| 新增硬件传感器 | driver_* → hal_interface → feature_* | 第二章 |
| 硬件联动业务 | feature_* 或 app_coordinator | 第三章 |
| 新增事件/命令 | common_data_types.h → app_coordinator | 第四章 |
| 对接新云平台 | service_* → app_coordinator注册回调 | 第五章 |
| 修改反馈效果 | feature_feedback_manager | 直接修改 |

---

## 七、按钮 + LED + Mock 测试落地示例（本仓库）

本仓库已按本手册规范新增了一个可直接复用的试点：

- Driver 层：
  - `components/driver_button`
  - `components/driver_led`
- HAL 层：
  - `hal_interface.h` 新增 button/led 抽象
  - `hal_esp32.c` 接入真实 driver
  - `hal_mock.c` 提供 Host 假实现
- Feature 层：
  - `components/feature_button_led_controller`
  - 复杂逻辑：单击常亮、双击心跳闪烁、长按 panic 快闪并自动恢复
- Host Mock 测试：
  - `tests/host_poc/components/mocked_feature_button_led_port`
  - `tests/host_poc/main/test_app_main.c`

### 运行 Host Mock 测试

```bash
bash scripts/test_host_poc.sh
```

或手动执行：

```bash
cd tests/host_poc
idf.py --preview set-target linux
idf.py --preview build
printf '*\n' | ./build/host_poc.elf
```

### 切换到真机测试

```bash
idf.py set-target esp32    # 或你的目标芯片
idf.py build
idf.py -p <PORT> flash monitor
```

> 说明：按钮/LED/蜂鸣器引脚已改为 Kconfig 可配置，不需要再改源码。
> 配置入口：`idf.py menuconfig` → `Component config` → `HAL ESP32 Pin Configuration`。
> 关键配置项：`HAL_ESP32_BUZZER_GPIO`、`HAL_ESP32_LED_GPIO`、`HAL_ESP32_BUTTON_GPIO`、`HAL_ESP32_BUTTON_ACTIVE_LEVEL`。

### 文件修改检查清单

**每次修改前确认：**
- [ ] 是否遵循层级依赖（上层→下层）
- [ ] 硬件操作是否通过 HAL
- [ ] 是否更新了 CMakeLists.txt 依赖
- [ ] Mock 实现是否同步更新

**提交前确认：**
- [ ] `idf.py build` 编译通过
- [ ] 无跨层依赖警告

### 命名规范

| 类型 | 格式 | 示例 |
|-----|------|------|
| Driver组件 | `driver_<硬件>` | driver_temp_sensor |
| Feature组件 | `feature_<功能>` | feature_temp_monitor |
| Service组件 | `service_<服务>` | service_cloud_client |
| 命令枚举 | `CMD_<模块>_<动作>` | CMD_TEMP_HIGH_WARNING |
| HAL函数 | `hal_<硬件>_<操作>` | hal_temp_read |

---

## 八、Host-Mock 单元测试（Unity + CMock）

为减少“编译-烧录-观察”循环成本，项目已提供 Host 侧 POC：

```
tests/host_poc/
├── CMakeLists.txt
├── main/
│   ├── CMakeLists.txt
│   └── test_app_main.c
└── components/
    └── mocked_feedback_hal/
```

### 运行方式

```bash
bash scripts/test_host_poc.sh
```

或手动运行：

```bash
cd tests/host_poc
idf.py --preview set-target linux
idf.py --preview build
printf '*\n' | ./build/host_poc.elf
```

### 关键约束

- Host 工程根 `CMakeLists.txt` 必须 `set(COMPONENTS main)`，避免自动拉入全部组件
- Mock 通过 `idf_component_mock` 自动生成，配置文件在 `mock/mock_config.yaml`
- 业务逻辑组件需通过 HAL Port（例如 `feedback_hal.h`）解耦，禁止在策略逻辑中直接 include 底层驱动头
- 需要 Ruby 环境用于 CMock 代码生成

### 建议迁移顺序

1. 先迁移“纯决策逻辑 + 错误注入”场景
2. 再扩展到 MQTT 重连、OTA 回滚、NVS 异常路径
3. 保持主工程真机构建和 Host 测试双路径都可通过
