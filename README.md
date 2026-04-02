# ESP-IDF CDA Template

English | [简体中文](./README.zh-CN.md)

Component-Driven Architecture (CDA) template for ESP-IDF projects.

Validated with ESP-IDF v5.4.2 on:

- ESP32
- ESP32-C3
- ESP32-S3

This repository is a reusable template, not a finished product bound to a fixed board or product line. It provides:

- A layered CDA structure for `driver -> HAL -> feature/service -> coordinator`
- A working button / LED / buzzer sample flow
- A Linux Host Mock test path for business logic and state machines
- Script wrappers for consistent ESP-IDF and Host Mock workflows

## Prerequisites

- ESP-IDF v5.4+
- Ruby (required for host mock tests using CMock)

The repository provides wrapper scripts that try to discover a common local ESP-IDF installation automatically:

- `./scripts/idf.sh`
- `./scripts/with-idf.sh`

## Quick Start

```bash
# 1. Initialize project
./init_project.sh

# 2. Set target chip
./scripts/idf.sh set-target esp32c2  # or esp32, esp32s3, etc.

# 3. Build and flash
./scripts/idf.sh build
./scripts/idf.sh -p /dev/ttyUSB0 flash monitor
```

If you need to run an arbitrary command inside the ESP-IDF environment, use:

```bash
./scripts/with-idf.sh <command> [args...]
```

## Host Mock Test (POC)

Linux host test project is under `tests/host_poc` and uses Unity + CMock (`idf_component_mock`).

```bash
# Run host-side mock tests (no board required)
bash scripts/test_host_poc.sh
```

Manual run:

```bash
cd tests/host_poc
../../scripts/with-idf.sh idf.py -B build-linux --preview set-target linux
../../scripts/with-idf.sh idf.py -B build-linux --preview build
printf '*\n' | ./build-linux/host_poc.elf
```

Script sanity check:

```bash
bash tests/scripts/test_script_wrappers.sh
```

## Current Scope

What exists today:

- `main/` boots NVS, creates shared FreeRTOS resources, and starts `app_coordinator`
- `app_coordinator` wires button events to feature commands
- `feature_button_led_controller` implements a small button-driven LED/buzzer state machine
- `feature_feedback_manager` + `feedback_policy` implement feedback mapping
- `tests/host_poc` exercises mockable logic on the Linux host

What does not exist yet:

- A product-specific board definition
- A production `service_*` stack
- A fixed hardware smoke-test app
- Product-specific workflows such as factory calibration or dedicated debug panels

## Architecture

```
┌─────────────────────────────────────────┐
│           Coordinator Layer             │  ← State machine, message dispatch
│         (app_coordinator)               │
├─────────────────────────────────────────┤
│            Feature Layer                │  ← Business logic
│     (feature_feedback_manager, ...)     │
├─────────────────────────────────────────┤
│            Service Layer                │  ← Common services (WiFi, MQTT, etc.)
│        (service_*, optional)            │
├─────────────────────────────────────────┤
│             HAL Layer                   │  ← Hardware abstraction
│          (hal_interface)                │
├─────────────────────────────────────────┤
│            Driver Layer                 │  ← Hardware drivers
│      (driver_buzzer, driver_*)          │
└─────────────────────────────────────────┘
```

## Layer Rules

| Layer | Can Call | Cannot Call |
|-------|----------|-------------|
| Coordinator | Feature, Service, HAL | Driver |
| Feature | HAL, Service | Driver, other Feature |
| Service | HAL | Feature, Driver |
| HAL | Driver | - |
| Driver | ESP-IDF only | - |

## Project Structure

```
├── main/                    # Entry point
├── components/
│   ├── app_coordinator/     # Main state machine
│   ├── common_data_types/   # Shared types and commands
│   ├── hal_interface/       # HAL interface definitions
│   ├── hal_esp32/           # Real hardware implementation
│   ├── hal_mock/            # Mock for testing
│   ├── driver_button/       # Button driver example
│   ├── driver_led/          # LED driver example
│   ├── driver_buzzer/       # Buzzer driver example
│   ├── feature_feedback_manager/  # Feedback feature example
│   ├── feedback_policy/     # Mockable feedback policy
│   └── feature_button_led_controller/  # Mockable LED/button controller
├── docs/
│   └── development-guide.md # Detailed development guide
├── scripts/                 # ESP-IDF and test workflow wrappers
└── tests/host_poc/          # Linux host-side mock test project
```

## Adding New Hardware

1. Create `components/driver_<name>/`
2. Add HAL interface in `hal_interface.h`
3. Implement in `hal_esp32.c` and `hal_mock.c`
4. Create a Feature or Service component if business logic is needed
5. Add Host Mock seams when the behavior should be testable without hardware

## Adding New Commands

1. Add enum in `common_data_types.h`
2. Handle in `app_coordinator.c`
3. Keep high-frequency logic out of the coordinator loop when a dedicated task is more appropriate

See `docs/development-guide.md` and `AGENTS.md` for the current architecture, workflow, and verification rules.
