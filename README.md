# ESP-IDF CDA Template

Component-Driven Architecture (CDA) template for ESP-IDF projects.

## Prerequisites

- ESP-IDF v5.4+
- Ruby (required for host mock tests using CMock)

## Quick Start

```bash
# 1. Initialize project
./init_project.sh

# 2. Set target chip
idf.py set-target esp32c2  # or esp32, esp32s3, etc.

# 3. Build and flash
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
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
idf.py --preview set-target linux
idf.py --preview build
printf '*\n' | ./build/host_poc.elf
```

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
│   ├── driver_buzzer/       # Example driver
│   └── feature_feedback_manager/  # Example feature
├── docs/
│   └── development-guide.md # Detailed development guide
└── init_project.sh          # Project initialization script
```

## Adding New Hardware

1. Create `components/driver_<name>/`
2. Add HAL interface in `hal_interface.h`
3. Implement in `hal_esp32.c` and `hal_mock.c`
4. Create Feature component if business logic needed

## Adding New Commands

1. Add enum in `common_data_types.h`
2. Handle in `app_coordinator.c`

See `docs/development-guide.md` for detailed instructions.
