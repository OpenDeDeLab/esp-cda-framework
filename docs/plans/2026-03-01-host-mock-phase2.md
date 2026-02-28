# Host-Mock Phase2 Scope (OTA / MQTT / NVS)

## 目标

在 `tests/host_poc` 骨架稳定后，扩展到商业项目高风险路径，优先覆盖：

1. MQTT 重连退避
2. OTA 失败回滚
3. NVS 空间不足处理

## 场景与接口边界

### 1) MQTT 重连指数退避

- 业务组件：`service_mqtt_manager`（待创建/重构）
- Port 接口：
  - `mqtt_port_connect()`
  - `mqtt_port_sleep_ms()`
  - `mqtt_port_now_ms()`
- 首批测试用例：
  1. 首次失败后等待 1s
  2. 连续失败等待 1/2/4/8s
  3. 达到上限后封顶
  4. 成功连接后重置退避窗口
  5. 非可重试错误立即退出

### 2) OTA 下载中断与回滚

- 业务组件：`service_ota_agent`（待创建/重构）
- Port 接口：
  - `ota_port_http_read()`
  - `ota_port_write_image_chunk()`
  - `ota_port_abort()`
  - `ota_port_mark_invalid_rollback()`
- 首批测试用例：
  1. 下载中途读失败时中止并清理
  2. 分区写失败时中止并上报
  3. 固件头校验失败拒绝升级
  4. 校验通过后才允许切换启动分区
  5. 回滚标记失败时返回错误码

### 3) NVS 空间不足

- 业务组件：`service_storage_manager`（待创建/重构）
- Port 接口：
  - `storage_port_set_blob()`
  - `storage_port_erase_oldest()`
  - `storage_port_commit()`
- 首批测试用例：
  1. `NOT_ENOUGH_SPACE` 后触发清理
  2. 清理一次后写入成功
  3. 清理失败时返回错误
  4. 连续失败触发降级策略
  5. commit 失败可被上层捕获

## 实施原则

1. 先接口后实现：先定义 Port Header，再写用例
2. 每个业务点至少包含 1 条错误注入测试
3. 每次迁移后同时执行：
   - `idf.py build`（真机路径）
   - `bash scripts/test_host_poc.sh`（Host 路径）
