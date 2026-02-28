# Host-Mock Testing Architecture Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 在不影响现有真机开发流程的前提下，为本仓库建立可持续扩展的 Linux Host Mock 自动化测试能力（Unity + CMock）。

**Architecture:** 采用“主工程保持 ESP32 目标 + 独立 Host-Test 子工程”的双轨模式。业务逻辑逐步从硬件实现中解耦到可 Mock 的 HAL 接口，Host 侧通过 `idf_component_mock` 自动生成桩代码，仅引入测试需要的最小组件集合。这样既能保障当前交付节奏，也能快速获得毫秒级回归反馈。

**Tech Stack:** ESP-IDF v5.4.x, Unity, CMock, Linux target (`idf.py --preview set-target linux`), `idf_component_mock`, GitHub Actions/本地 CI Shell。

## Context7 调研结论（用于本计划约束）

1. Host 测试需使用 Linux target，标准流程是 `set-target linux` + `build` + 运行可执行文件。  
   Source: https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32c6/api-guides/host-apps
2. Mock 生成在 ESP-IDF 中应使用 `idf_component_mock`（不是 `cmock_create_mock`）。  
   Source: https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32c6/api-guides/unit-tests
3. 需要 `mock/mock_config.yaml` 配置 CMock 插件。  
   Source: https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32c6/api-guides/unit-tests
4. Host 工程根 `CMakeLists.txt` 需设置 `set(COMPONENTS main)`，防止自动拉入全部组件。  
   Source: https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32c6/api-guides/unit-tests
5. CMock 需要 Ruby，且仅对 Linux Host Mock 路径生效。  
   Source: https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32c6/api-guides/unit-tests

## 关键实施策略

1. 不直接改主工程 target（当前主工程含 `main/idf_component.yml` 的硬件依赖，linux 解析会失败）。  
2. 先新增 `tests/host_poc` 子工程做 POC，再回流改造主业务组件。  
3. POC 优先覆盖“纯业务决策 + HAL 调用编排”，避免第一阶段卷入 OTA/MQTT 全链路。  
4. 采用 TDD：先写失败测试，再写最小实现。  

### Task 1: 建立独立 Host 测试工程骨架

**Files:**
- Create: `tests/host_poc/CMakeLists.txt`
- Create: `tests/host_poc/main/CMakeLists.txt`
- Create: `tests/host_poc/main/test_app_main.c`
- Create: `tests/host_poc/sdkconfig.defaults`

**Step 1: Write the failing test**

```c
// tests/host_poc/main/test_app_main.c
#include "unity.h"

TEST_CASE("host scaffold boots", "[host_poc]") {
    TEST_ASSERT_TRUE(1);
}

void app_main(void) {}
```

**Step 2: Run test to verify it fails**

Run: `cd tests/host_poc && idf.py --preview set-target linux && idf.py build`  
Expected: FAIL（因 CMake 工程尚未正确配置）

**Step 3: Write minimal implementation**

```cmake
# tests/host_poc/CMakeLists.txt
cmake_minimum_required(VERSION 3.16)
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(host_poc)
```

```cmake
# tests/host_poc/main/CMakeLists.txt
idf_component_register(SRCS "test_app_main.c"
                       INCLUDE_DIRS "."
                       REQUIRES unity)
```

**Step 4: Run test to verify it passes**

Run: `cd tests/host_poc && idf.py build`  
Expected: PASS，生成 `build/host_poc.elf`

**Step 5: Commit**

```bash
git add tests/host_poc
git commit -m "test(host): scaffold linux host unity project"
```

### Task 2: 提取试点业务逻辑组件（与硬件解耦）

**Files:**
- Create: `components/feedback_policy/include/feedback_policy.h`
- Create: `components/feedback_policy/private_include/feedback_hal.h`
- Create: `components/feedback_policy/feedback_policy.c`
- Create: `components/feedback_policy/CMakeLists.txt`
- Modify: `components/feature_feedback_manager/feature_feedback_manager.c`
- Modify: `components/feature_feedback_manager/CMakeLists.txt`

**Step 1: Write the failing test**

```c
TEST_CASE("warning feedback maps to 2 beeps", "[feedback_policy]") {
    // 先调用待实现 API，预期当前编译找不到符号
    TEST_ASSERT_EQUAL(ESP_OK, feedback_policy_show(FEEDBACK_WARNING));
}
```

**Step 2: Run test to verify it fails**

Run: `cd tests/host_poc && idf.py build`  
Expected: FAIL with unresolved `feedback_policy_show`

**Step 3: Write minimal implementation**

```c
// feedback_policy.c
#include "feedback_policy.h"
#include "feedback_hal.h"

esp_err_t feedback_policy_show(feedback_type_t type) {
    switch (type) {
        case FEEDBACK_SUCCESS: return feedback_hal_buzzer_beep(1, 100, 0);
        case FEEDBACK_WARNING: return feedback_hal_buzzer_beep(2, 100, 100);
        case FEEDBACK_ERROR:   return feedback_hal_buzzer_beep(3, 100, 100);
        default: return ESP_ERR_INVALID_ARG;
    }
}
```

并让 `feature_feedback_manager` 调 `feedback_policy_show`，不再直接调 `hal_buzzer_beep`。

**Step 4: Run test to verify it passes**

Run: `idf.py build`  
Expected: PASS（此时行为测试尚未加 Mock 断言）

**Step 5: Commit**

```bash
git add components/feedback_policy components/feature_feedback_manager
git commit -m "refactor(feedback): extract feedback policy with HAL port interface"
```

### Task 3: 引入 CMock 自动生成 HAL Mock

**Files:**
- Create: `tests/host_poc/components/mocked_feedback_hal/CMakeLists.txt`
- Create: `tests/host_poc/components/mocked_feedback_hal/mock/mock_config.yaml`
- Modify: `tests/host_poc/CMakeLists.txt`
- Modify: `tests/host_poc/main/CMakeLists.txt`

**Step 1: Write the failing test**

```c
TEST_CASE("success feedback calls buzzer once", "[feedback_policy]") {
    // 期望调用 mock_feedback_hal_buzzer_beep(1, 100, 0)
    // 当前 mock 组件还不存在，先失败
}
```

**Step 2: Run test to verify it fails**

Run: `cd tests/host_poc && idf.py build`  
Expected: FAIL（缺失 Mock 头/符号）

**Step 3: Write minimal implementation**

```cmake
# tests/host_poc/components/mocked_feedback_hal/CMakeLists.txt
idf_component_get_property(policy_dir feedback_policy COMPONENT_OVERRIDEN_DIR)
idf_component_mock(
    INCLUDE_DIRS "${policy_dir}/private_include"
    REQUIRES freertos
    MOCK_HEADER_FILES "${policy_dir}/private_include/feedback_hal.h"
)
```

```yaml
# tests/host_poc/components/mocked_feedback_hal/mock/mock_config.yaml
:cmock:
  :plugins:
    - expect
    - expect_any_args
    - return_thru_ptr
    - ignore
    - callback
```

并在 `tests/host_poc/CMakeLists.txt` 里追加 `EXTRA_COMPONENT_DIRS` 指向：
- `../../components/feedback_policy`
- `components/mocked_feedback_hal`

**Step 4: Run test to verify it passes**

Run: `cd tests/host_poc && idf.py build`  
Expected: PASS，生成 `Mockfeedback_hal.*`

**Step 5: Commit**

```bash
git add tests/host_poc
git commit -m "test(host): add cmock generated feedback HAL mocks"
```

### Task 4: 用 Unity + CMock 完成首批高价值用例

**Files:**
- Modify: `tests/host_poc/main/test_app_main.c`

**Step 1: Write the failing test**

```c
TEST_CASE("warning triggers 2 beeps", "[feedback_policy]") {
    feedback_hal_buzzer_beep_ExpectAndReturn(2, 100, 100, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feedback_policy_show(FEEDBACK_WARNING));
}

TEST_CASE("hal failure bubbles up", "[feedback_policy]") {
    feedback_hal_buzzer_beep_ExpectAndReturn(3, 100, 100, ESP_FAIL);
    TEST_ASSERT_EQUAL(ESP_FAIL, feedback_policy_show(FEEDBACK_ERROR));
}

TEST_CASE("invalid feedback rejected", "[feedback_policy]") {
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, feedback_policy_show((feedback_type_t)999));
}
```

**Step 2: Run test to verify it fails**

Run: `cd tests/host_poc && idf.py build && ./build/host_poc.elf`  
Expected: FAIL（调用路径或参数未完全匹配）

**Step 3: Write minimal implementation**

调整 `feedback_policy_show()` 映射和返回值透传，直到满足上述断言。

**Step 4: Run test to verify it passes**

Run: `cd tests/host_poc && idf.py build && ./build/host_poc.elf`  
Expected: PASS（全部 case 通过）

**Step 5: Commit**

```bash
git add tests/host_poc/main/test_app_main.c components/feedback_policy
git commit -m "test(feedback): cover mapping, error propagation and invalid input"
```

### Task 5: 将 Host 测试纳入仓库标准流程

**Files:**
- Create: `scripts/test_host_poc.sh`
- Modify: `README.md`
- Modify: `docs/development-guide.md`

**Step 1: Write the failing test**

```bash
#!/usr/bin/env bash
set -euo pipefail
cd tests/host_poc
idf.py build
./build/host_poc.elf
```

先运行一次，预期脚本/权限或路径问题导致失败。

**Step 2: Run test to verify it fails**

Run: `bash scripts/test_host_poc.sh`  
Expected: FAIL（首次常见为权限或未切 target）

**Step 3: Write minimal implementation**

完善脚本：
- 自动检查 `ruby -v`
- 自动执行 `idf.py --preview set-target linux`（首次）
- 构建并运行测试可执行

**Step 4: Run test to verify it passes**

Run: `bash scripts/test_host_poc.sh`  
Expected: PASS

**Step 5: Commit**

```bash
git add scripts/test_host_poc.sh README.md docs/development-guide.md
git commit -m "chore(test): add host-poc test script and developer docs"
```

### Task 6: 阶段二规划（OTA/MQTT 关键路径）准备任务

**Files:**
- Create: `docs/plans/2026-03-xx-host-mock-phase2.md`

**Step 1: Write the failing test**

列出目标场景但暂不实现：
- MQTT 重连指数退避
- OTA 下载中断与回滚
- NVS 写满后的清理/降级

**Step 2: Run test to verify it fails**

Run: 设计评审会议  
Expected: FAIL（如果未明确接口边界与 Mock 点）

**Step 3: Write minimal implementation**

为每个场景定义：
- 业务组件边界
- HAL/Service Port 接口
- 对应 Mock 组件名
- 首批 5 个测试用例

**Step 4: Run test to verify it passes**

Run: 评审通过并冻结 Phase2 计划  
Expected: PASS

**Step 5: Commit**

```bash
git add docs/plans/2026-03-xx-host-mock-phase2.md
git commit -m "docs(test): define phase2 host-mock coverage for ota/mqtt/nvs"
```

## 验收标准（POC 完成定义）

1. `tests/host_poc` 可在无开发板情况下本地稳定执行。  
2. 至少 3 个业务用例 + 1 个错误注入用例通过。  
3. 业务逻辑不再直接依赖底层驱动头文件。  
4. 文档中有标准执行命令与排错说明。  
5. 新增代码与主工程现有编译链不冲突（`idf.py build` for esp32 仍通过）。

