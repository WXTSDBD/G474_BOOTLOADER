# Flash 布局（阶段 0）— STM32F103Cx 64KB

本表为后续 A/B、Recovery、元数据、CRC 的**单一事实来源**。换芯片时优先改 `boot_layout.h` + `fpt.c` / 分散加载，再同步本文件。

**硬件页大小**：STM32F103 中密度为 **1KB**（`0x400`）。

## 地址总表

| 区域 | 起始地址 | 结束地址（不含） | 大小 | 说明 |
|------|----------|------------------|------|------|
| **Boot**（主 Bootloader） | `0x0800_0000` | `0x0800_5000` | 20 KB | 与 `F1_OTA.sct` 中 `LR_IROM1 0x5000` 一致；含 UART OTA 与跳转逻辑。 |
| **Recovery** | `0x0800_0000` | `0x0800_5000` | 20 KB | **本芯片上与 Boot 同区**：极小 Flash 下不单独划物理 Recovery 分区；逻辑上“进 Recovery”= 进本 Boot 流程（UART 可写其它槽）。换更大容量芯片时可拆成独立分区。 |
| **Slot A** | `0x0800_5000` | `0x0800_A000` | 20 KB (`0x5000`) | APP1 链接基址 = 起点；20×1KB 页。 |
| **Slot B** | `0x0800_A000` | `0x0800_F000` | 20 KB (`0x5000`) | APP2 链接基址；与 A 对称。 |
| **Flash 保留（未映射槽）** | `0x0800_F000` | `0x0800_FC00` | 3 KB (`0xC00`) | 槽 B 与元数据页之间未用；勿链接 APP。 |
| **元数据 / 保留** | `0x0800_FC00` | `0x0801_0000` | 1 KB | 最后一页：`boot_meta_t` + 保留；**禁止** OTA 写入该页。 |

## 元数据页内布局（阶段 3，`boot_meta.h`）

本页前 **256 字节**为持久化结构体 `boot_meta_t`（`#pragma pack(1)`），与源码 **唯一对应**；其余字节（`0x100`～`0x3FF`）保留未用。

| 偏移（相对 `BOOT_METADATA_PAGE_START`） | 字段 | 大小 | 说明 |
|----------------------------------------|------|------|------|
| `0x00` | `magic` | 4 | `BOOT_META_MAGIC` = `0xB007A51E` |
| `0x04` | `version` | 4 | `BOOT_META_VERSION`（当前为 1） |
| `0x08` | `active_slot` | 1 | 活动槽（`0` = A，`1` = B，`0xFF` = 未用） |
| `0x09` | `pending_slot` | 1 | 待试跑槽 |
| `0x0A` | `boot_attempts` | 1 | 启动尝试（阶段 4） |
| `0x0B` | `health_ok` | 1 | 健康位（阶段 4） |
| `0x0C` | `upgrade_state` | 4 | 升级状态（阶段 7 上报） |
| `0x10` | `ota_target_slot` | 1 | 下一包 UART OTA 目标槽：`0`=A，`1`=B，`0xFF`（`BOOT_OTA_TARGET_USE_INACTIVE`）= 按 inactive 推导（兼容旧行为） |
| `0x11` … `0xFB` | `reserved` | 235 | 填充至 `update_flag` 前 |
| `0xFC` | `update_flag` | 4 | 与 **`BOOT_UPDATE_FLAG_ADDR`（`0x0800FCFC`）同址** |

- **读写**：`boot_meta_load` / `boot_meta_commit`（单页擦除后写回 256 字节）。
- **仅写升级请求**：可向 `BOOT_UPDATE_FLAG_ADDR` 写 `BOOT_UPDATE_FLAG`；`boot_meta_load` 在 magic 无效时仍会保留该字。
- **UART OTA 烧写成功后**（`service_erase_and_program_app`）：`active_slot` = 本次写入槽，`pending_slot` = `0xFF`（无试跑 pending），`ota_target_slot` = `0xFF`；`NVIC_SystemReset` 后启动由 `service_pick_boot_base` 走 **active**（pending 无效故不优先试跑）。

## Boot 串口上报（阶段 7）

- 单行摘要：`boot_telemetry_log_line()` → `[tel] state=<name> meta=flash|default ustate=… act=… pend=… ota_tgt=… att=… health=… uf=…`（`state` 来自 `boot_state_str(boot_state_get())`，其余字段来自当前 `boot_meta_load()`）。
- 调用时机：`boot_state_run` 内 banner 后、复位决策后、进入烧写前、跳转 APP 前；下载失败 / 跳转失败时也会打一行。

## UART OTA 包（32 字节头 + payload，`ota_image.h`）

串口仍为先 **4 字节小端总长度**，再 **连续数据**：

- **裸 bin（兼容旧工具）**：总长度 = `len(bin)`，数据以向量表开头；Boot 打 `[ota] image layout: raw bin ...`，槽由 `ota_target_slot` 或 inactive 决定。
- **OTA 封装**：总长度 = `32 + payload_size`，前 32 字节为 `ota_image_header_t`（`magic = 0x0FA470A1`，`hdr_version = 1`，`target_slot` 0=A / 1=B，`payload_size` = 后面裸 bin 长度）；Boot 打 `[ota] image layout: OTA wrapper ...`，**仅将 payload 写入对应槽**（头不写入 Flash）。`flags & 1` 非零时校验 `payload_crc32`（IEEE 多项式）。

**合并 OTA 槽**（A+B 连续，用于“单镜像最大长度”校验）：

- 起点：`BOOT_APP_START_ADDRESS`（`0x0800_5000`）
- 最大长度：`BOOT_APP_SLOT_SIZE_MAX` = `0xAC00`（44032 字节）= 从槽 A 首到元数据页前（含 A+B 与中间 3KB 间隙的连续跨度；协议校验用）
- **UART 整包 RAM 缓冲**：`BOOT_MAX_BIN_SIZE`（当前 16 KB）可能小于单槽 Flash 容量；再大需更大 SRAM 或流式编程。

## 与源码宏的对应

| 宏 | 含义 |
|----|------|
| `BOOT_BOOTLOADER_START` / `BOOT_BOOTLOADER_SIZE` | Boot 区 |
| `BOOT_RECOVERY_START` / `BOOT_RECOVERY_SIZE` | 逻辑 Recovery（本工程 = Boot 同址） |
| `BOOT_SLOT_A_START` / `BOOT_SLOT_A_SIZE` | Slot A |
| `BOOT_SLOT_B_START` / `BOOT_SLOT_B_SIZE` | Slot B |
| `BOOT_METADATA_PAGE_START` | 元数据页首地址（`boot_meta_t` 见上表） |
| `BOOT_APP_START_ADDRESS` | 当前 APP 入口（= Slot A 首） |
| `BOOT_APP_SLOT_SIZE_MAX` | 单镜像允许的最大字节数（A+B 至元数据前） |

## ASCII 示意

```
0x08000000  [ Boot / Recovery  20KB ]
0x08005000  [ Slot A           20KB ]
0x0800A000  [ Slot B           20KB ]
0x0800F000  [ (reserved 3KB)   ]
0x0800FC00  [ Metadata 1KB     ]
0x08010000  64KB end
```
