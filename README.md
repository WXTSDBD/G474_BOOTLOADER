# STM32G4 Bootloader（UART Paged OTA + 外部 SPI 历史槽）

这份文档**只描述 Bootloader 侧的总体流程实现**（外部 SPI 暂存 `.ota` → 下次启动安装到内部 Flash → 跳转 APP），用于后续维护/移植时快速定位“策略在哪里、状态在哪里、数据放哪里”。

---

## 总体设计（你当前实现的 Scheme）

- **传输层**：UART 分页下载（512B/page + CRC32 + ACK/NACK 重传）
- **暂存层**：外部 SPI NOR（W25Q）保存完整 `.ota` 文件，提供 **3 个 history slot**
- **安装层**：Bootloader 在下次启动时将外部 SPI 的 **payload 流式写入内部 Flash（Slot A）**
- **可靠性**：
  - UART **每页 CRC32**，错误 NACK 重传（≤10）
  - `.ota` 头部携带 **payload_crc32**，在 SPI 上对 payload 做整包校验
  - `PENDING/INSTALLING` 状态确保掉电重启后不会跳入“半写入”的 APP
- **恢复**：
  - 内部向量表无效时，尝试从外部 SPI persist 区的 `last_good` 恢复
  - Goal4：APP 健康握手失败达到阈值后，尝试从历史槽回滚（或停留等待串口 OTA）

---

## 关键模块与入口（从哪里读流程）

- **Boot 决策/状态机入口**：`bootloader_ota/boot_service.c`
  - 冷启动时扫描外部 SPI 完整性并刷新 meta
  - 处理 `PENDING/INSTALLING` 安装
  - 处理 `update_flag` 进入 UART OTA 模式或跳转 APP
  - Goal4：boot_attempts/health_ok 的策略与回滚
- **UART 分页接收（推荐路径）**：`bootloader_ota/paged_download.c`
  - 接收 16B paged header
  - 逐页接收 512B + 4B CRC32，ACK/NACK + 重传
  - 写外部 SPI 为“完整 `.ota`（含 32B OTA 头）”
  - END 后对 SPI 上的 payload 做整包 CRC 校验
  - 写 meta 为 `PENDING`（安装在下次启动执行）
- **外部 SPI 读写封装**：`ext_ota/ext_ota_storage.c`
  - slot 读写/擦除（slot0..slot2）
  - persist 区（slot3）A/B record 写入（`last_good` 等）
- **布局/地址单一来源**：
  - 内部 Flash 布局：`bootloader_ota/boot_layout.h`
  - 外部 SPI 布局：`ext_ota/ext_ota_layout.h`
- **Boot meta（内部 Flash 一页 256B）**：`bootloader_ota/boot_meta.h/.c`
  - `upgrade_state`、`update_flag`、history cursor、slot image len、Goal4 字段等

---

## 存储与状态（必须先讲清）

### 内部 Flash（Bootloader 管理）

- **Bootloader 区**：`0x08000000` 起（大小由链接脚本决定）
- **内部 APP Slot A（唯一内部安装目标）**：`0x08010000`
- **Boot Meta Page（1 页 / 256B struct）**：`0x0800FC00`
  - `update_flag` 字段偏移为 `0xFC`（用来触发进入 OTA 模式）
  - 这页是 Bootloader 与 APP 的“握手共享区”，Goal4 也依赖它

> 你当前实现是**单内部槽（A）**。外部 SPI 的“三槽”只用于历史缓存/回滚，不等价于内部 A/B。

### 外部 SPI NOR（W25Q）

- **slot0..slot2**：每个槽存放一份完整 `.ota` 文件（offset 0 为 OTA 头）
- **persist 区（slot3）**：用于保存 `last_good` 等“跨 bootloader 重刷仍保留”的数据（A/B record + seq + self CRC）

---

## `.ota` 文件（Bootloader 假设）

Bootloader 期望外部 SPI slot 内从 offset 0 开始是一份“OTA 包装”的镜像：

- 头部：32B 小端（magic/version/flags/payload_size/payload_crc32…）
- payload：紧随其后（即实际要写入内部 Flash `0x08010000` 的内容）

你的当前策略里 **payload CRC flag 关闭会被视为无效**（完整性扫描时会把该 slot 当作 EMPTY/INVALID，不参与选择/回滚）。

相关定义：`bootloader_ota/ota_image.h`

---

## UART Paged OTA（接收与落盘流程）

### Host → MCU 传输规则（paged 模式）

- 先发 **16B paged header**（magic/version/bin_len/slot…）
  - 注意：**header 中的 slot 字段在 MCU 侧被忽略**
  - 实际写入哪个外部 SPI 槽由 boot meta 的 cursor 与空槽检测决定
- 然后循环发送 pages：
  - 每页：**512B 数据 + 4B CRC32（对这 512B 计算）**
  - MCU 校验后 ACK；失败则 NACK，Host 重发同一页（最多 10 次）
- 最后发送 END byte，MCU ACK
- MCU 在 END 后会对 SPI 中的 payload 做一次 **整包 CRC32**（与 OTA 头 `payload_crc32` 比较）
- 校验成功后写 meta：
  - `upgrade_state = PENDING`
  - `ext_staged_slot/ext_staged_len` 指向刚落盘的 SPI 槽与长度
  - `ext_slot_image_len[slot]` 更新为该 `.ota` 总长度
  - `ext_ota_staging_cursor` 前移（round-robin）

实现：`bootloader_ota/paged_download.c`

---

## 安装（SPI → 内部 Flash Slot A）

安装不在 UART 下载阶段完成，而是在**下一次启动**由 boot 决策逻辑触发（或在 INSTALLING 状态下重启后继续）。

### 触发条件

启动时若 boot meta 满足：

- `upgrade_state == PENDING` 或 `upgrade_state == INSTALLING`
- `ext_staged_len` 合法，`ext_staged_slot` 合法

Bootloader 就会执行“从 SPI 流式安装到内部 Flash Slot A”。

### 掉电安全：为什么一定要 INSTALLING

安装前会先把 `upgrade_state` 写为 `INSTALLING` 并提交到 meta page，然后才擦写内部 Flash。

这样即使在擦写过程中掉电重启：

- 下次启动依然会走“恢复安装/重装”路径
- **不会**因为内部向量表处于不确定状态而误跳入半写入的 APP

### 安装动作（流式，不整包入 RAM）

- 从外部 SPI 的 slot0..slot2（由 `ext_staged_slot` 指定）读 OTA 头，解析 payload offset/len
- 按 OTA 头策略对 SPI 中 payload 做 CRC32 校验（你当前完整性策略要求启用）
- 擦除内部 Flash（Slot A）对应范围
- 以 `BOOT_OTA_PAGE_SIZE` 为 chunk，从 SPI 读 payload 到 scratch buffer，再写入内部 Flash
- 写成功后：
  - 清除 pending（`upgrade_state=IDLE`、`ext_staged_len=0` 等）
  - 记录 `last_install_slot`
  - 更新外部 persist 区的 `last_good`（仅在安装成功时更新）
  - 冷复位（SystemReset），再走正常跳转流程

核心实现：`bootloader_ota/boot_service.c`

---

## 启动决策：进入 UART OTA 还是跳转 APP

Bootloader 的冷启动决策顺序（高优先级在前）：

- **1) 若存在 PENDING/INSTALLING**：优先执行安装（见上一节），安装成功后会 reset
- **2) 否则检查 `update_flag`**：
  - 若 `update_flag` 被 APP/Host 置位，则清除该 flag，并进入 UART OTA 模式（等待 paged header）
- **3) 否则尝试跳转 APP**：
  - 只有当内部 Slot A 的向量表有效时才跳转
  - 若向量无效，则尝试恢复（见“恢复与回滚”）

---

## Goal4：健康握手（boot_attempts / health_ok）

这是你当前用于“防止坏 APP 反复死循环重启”的安全策略（可开关）。

- Bootloader 在每次准备跳转 APP 前，会：
  - `boot_attempts++`
  - `health_ok = 0`
  - 写回 meta
- APP 启动后在完成最小初始化时应写回：
  - `boot_attempts = 0`
  - `health_ok = 1`

如果 `boot_attempts >= BOOT_MAX_BOOT_ATTEMPTS`：

- Bootloader 会拒绝继续跳转 APP
- 转入回滚/等待 OTA 的路径（见下一节）

配置：`bootloader_ota/boot_config.h`（`BOOT_GOAL4_ENABLE` / `BOOT_MAX_BOOT_ATTEMPTS`）

---

## 恢复与回滚（外部 SPI 历史槽）

### A. 内部向量表无效（auto-restore）

当内部 Slot A 向量无效时，Bootloader 会尝试从外部 persist 区读取 `last_good`：

- 若 `last_good_slot` 存在且该 slot 的镜像长度在 meta 中非 0
- 则执行 SPI→internal 的安装流程进行恢复
- 成功后 cold reset，再跳转 APP

> `last_good` 只会在“成功安装到内部”后更新，因此它代表“最后一次验证通过并成功写入内部的外部镜像来源”。

### B. Goal4 连续失败（history rollback）

当 `boot_attempts` 达到阈值时，Bootloader 会按 round-robin cursor 推导的顺序尝试从 history slots 回滚：

- `cursor = next paged destination slot`
- 顺序：`prev -> older -> newest`（基于 cursor 计算）

回滚本质上还是走同一条 SPI→internal 安装路径：成功即 reset；失败则尝试下一个 slot；全部失败则停留等待 UART OTA。

---

## APP 如何触发进入 Bootloader OTA

推荐做法是 **APP 写 meta.update_flag 然后 SystemReset**：

- APP 在运行时监听串口命令（如 `ENTER_OTA/#OTA/OTA/U`）
- 触发后将 `update_flag` 写为约定值，再 reset
- Bootloader 冷启动检测到 `update_flag` 后进入 UART OTA 等待

这样避免“运行态直接跳转到 bootloader”带来的外设/中断/堆栈状态污染问题。

---

## 扩展点（为可维护/可移植预留）

- **换芯片/换内部布局**：优先集中改 `bootloader_ota/boot_layout.h`（内部地址/大小）与对应链接脚本
- **换传输（如 CAN OTA）**：优先替换/扩展 `download` 层（paged receiver），保持安装与存储层不动
- **加策略/状态**：集中在 `bootloader_ota/boot_service.c`（决策、回滚、条件判断）
- **加错误码/上报**：沿用 `[err] code=0xCCRR` 的分类/原因编码模式，集中管理枚举

---

## 常见日志关键字（排障速查）

- `[paged] ...`：UART 分页接收过程（header/page/END/CRC）
- `[ext_ota] integrity: ...`：外部 SPI slot 完整性扫描与 meta 刷新
- `PENDING / INSTALLING`：表明下一次启动会安装/正在安装（掉电安全关键）
- `[goal4] ...`：健康握手与回滚相关
- `[err] code=0xCCRR ...`：错误分类/原因（便于上位机/日志解析）

