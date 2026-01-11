---
name: esp32-cda-development
description: Use when adding hardware, features, services, or commands to this ESP32-C2 project. Triggers on keywords like "新增硬件", "add sensor", "业务逻辑", "新增命令", "对接云平台"
---

# ESP32-C2 CDA Development

## Overview

This project uses CDA (Component-Driven Architecture) with 5 layers. **Always identify which layer your change belongs to before coding.**

## Quick Decision Flow

```dot
digraph task_routing {
    "What are you adding?" [shape=diamond];
    "New hardware sensor/actuator" [shape=box];
    "Business logic (multi-hardware)" [shape=box];
    "New event/command type" [shape=box];
    "Cloud/network service" [shape=box];

    "What are you adding?" -> "New hardware sensor/actuator" [label="hardware"];
    "What are you adding?" -> "Business logic (multi-hardware)" [label="logic"];
    "What are you adding?" -> "New event/command type" [label="event"];
    "What are you adding?" -> "Cloud/network service" [label="service"];

    "New hardware sensor/actuator" -> "Follow: Add Hardware Flow";
    "Business logic (multi-hardware)" -> "Follow: Add Business Logic Flow";
    "New event/command type" -> "Follow: Add Command Flow";
    "Cloud/network service" -> "Follow: Add Service Flow";
}
```

## Layer Rules (MUST follow)

| Layer | Can Call | Cannot Call |
|-------|----------|-------------|
| Coordinator | Feature, Service, HAL | Driver |
| Feature | HAL, Service | Driver, other Feature |
| Service | HAL | Feature, Driver |
| HAL | Driver | - |
| Driver | ESP-IDF only | - |

**Violation = Architecture bug. Fix before commit.**

## Add Hardware Flow

1. Create `components/driver_<name>/` with init/read functions
2. Add to `hal_interface.h`: `hal_<name>_init()`, `hal_<name>_read()`
3. Implement in `hal_esp32.c` (real) and `hal_mock.c` (simulated)
4. Create `feature_<name>_monitor/` if business logic needed
5. Add `CMD_<NAME>_*` to `common_data_types.h`

## Add Business Logic Flow

**Simple (single trigger):** Create new Feature component
```c
// feature_xxx.c - use HAL, send to queue
hal_led_set_color(255, 0, 0);
xQueueSend(s_queue, &msg, 0);
```

**Complex (multi-Feature coordination):** Add case in `app_coordinator.c`
```c
case CMD_XXX:
    feature_feedback_show(FEEDBACK_WARNING);
    break;
```

## Add Command Flow

1. Add enum in `common_data_types.h`: `CMD_<MODULE>_<ACTION>`
2. Add data field to `app_message_t` if needed
3. Add handler in `app_coordinator.c`
4. (Optional) Add event bit: `<MODULE>_READY_BIT`

## Add Service Flow

**Key rule:** Service CANNOT depend on Feature. Use callback injection:

```c
// service_xxx.h
typedef esp_err_t (*xxx_data_provider_t)(xxx_data_t *data);
esp_err_t service_xxx_register_provider(xxx_data_provider_t provider);

// app_coordinator.c - register the provider
service_xxx_register_provider(my_data_provider);
```

## Pre-Commit Checklist

- [ ] Layer dependencies correct (up→down only)
- [ ] Hardware ops go through HAL
- [ ] CMakeLists.txt REQUIRES updated
- [ ] hal_mock.c updated for new HAL functions
- [ ] `idf.py build` passes

## File Reference

| Task | Files to Modify |
|------|-----------------|
| Add hardware | driver_* → hal_interface.h → hal_esp32.c → hal_mock.c → feature_* |
| Add command | common_data_types.h → app_coordinator.c |
| Add service | service_* → app_coordinator.c (register callback) |
| Change feedback | feature_feedback_manager.c |
