# Flash / 存储布局（STM32G474 + 外部 SPI 历史槽，当前工程）

> 这份文件原先是 **STM32F103 + A/B 双槽** 时期的遗留说明。当前仓库已迁移为 **STM32G474**，并采用：
>
> - **片内单槽**：仅 1 个内部 APP 区（Slot A）
> - **外部 SPI NOR 三历史槽**：保存完整 `.ota`（32B 头 + payload），用于 staging / 回滚
>
> 因此本文已按源码实际实现重写。**单一事实来源**始终是：
> - 片内布局：`bootloader_ota/boot_layout.h`
> - 外部布局：`ext_ota/ext_ota_layout.h`
> - 元数据结构：`bootloader_ota/boot_meta.h`

---

## 片内 Flash（STM32G474）

### 基本参数

- **Flash 基址**：`0x0800_0000`
- **Flash 页大小**：`0x800`（2KB，见 `BOOT_FLASH_PAGE_SIZE`）
- **Bootloader 区**：`0x0800_0000` ~ `0x0800_FFFF`（64KB，见 `BOOT_BOOTLOADER_SIZE`）
- **APP Slot A**：`0x0801_0000` ~ `0x0801_FFFF`（64KB，见 `BOOT_SLOT_A_*`）
- **元数据页（Meta Page）**：`0x0800_FC00`（仅使用前 256B 结构体；其余字节保留）

### 地址总表（以 `boot_layout.h` 为准）

| 区域 | 起始地址 | 结束地址（不含） | 大小 | 说明 |
|------|----------|------------------|------|------|
| **Boot / Recovery** | `0x0800_0000` | `0x0801_0000` | 64KB | 本工程 Recovery 与 Boot 同区（逻辑概念）。 |
| **Meta Page** | `0x0800_FC00` | `0x0801_0000` | 1KB | 页内前 256B 为 `boot_meta_t`；`update_flag` 在该 256B 内偏移 `0xFC`。 |
| **APP Slot A** | `0x0801_0000` | `0x0802_0000` | 64KB | 内部唯一安装目标与跳转地址（`BOOT_APP_START_ADDRESS`）。 |

> 注意：Meta Page 处在 Bootloader 区的尾部页内（`0x0800_FC00`），因此 Bootloader 的链接/散装加载必须避开该页或至少保证运行时不覆盖 Meta。

---

## Boot Meta（片内 1 页中的前 256B）

定义：`bootloader_ota/boot_meta.h`（`boot_meta_t`，`#pragma pack(push,1)`）

关键字段摘要：

- `upgrade_state`：外部 SPI staging 的升级状态
  - `BOOT_EXT_UPGRADE_IDLE`
  - `BOOT_EXT_UPGRADE_PENDING`
  - `BOOT_EXT_UPGRADE_INSTALLING`（掉电安全关键）
- `ext_staged_len` / `ext_staged_slot`：外部 SPI 上待安装的**完整 `.ota` 总长度**与槽位
- `ext_ota_staging_cursor`：下一次 UART paged 下载写入的目标外部槽（round-robin）
- `ext_slot_image_len[3]`：外部 3 个历史槽各自“已知的 `.ota` 总长度”（供回滚/选择）
- `update_flag`：APP 置位后复位进入 Bootloader OTA

`update_flag` 的一致性约束（源码硬检查）：

- `BOOT_UPDATE_FLAG_ADDR == BOOT_METADATA_PAGE_START + 0xFC`
- `offsetof(boot_meta_t, update_flag) == 0xFC`

---

## 外部 SPI NOR（W25Q，3 槽历史 + persist 区）

布局：`ext_ota/ext_ota_layout.h`

| 区域 | 绝对基址 | 大小 | 说明 |
|------|----------|------|------|
| slot0 | `0x0000_0000` | 1MB | `.ota` 完整文件，从 offset0 开始是 32B OTA 头。 |
| slot1 | `0x0010_0000` | 1MB | 同上。 |
| slot2 | `0x0020_0000` | 1MB | 同上。 |
| persist | `0x0030_0000` | 1MB | A/B record KV 区：保存 `last_good` 等（跨 Bootloader 重刷仍保留）。 |

> 外部槽保存的是**完整 `.ota`**；安装到片内时会**剥离 32B 头**，只将 payload 写入 `0x0801_0000`。

---

## `.ota` 文件格式（32B 头 + payload）

定义：`bootloader_ota/ota_image.h`

- `magic = 0x0FA470A1`
- `hdr_version = 1`
- `target_slot = 0`（当前工程必须为 A）
- `flags.bit0 = 1`：要求校验 `payload_crc32`
- `payload_size`
- `payload_crc32`

> 当前 Bootloader 策略要求：外部 SPI 槽的有效镜像 **必须启用 CRC（flags.bit0=1）**，否则完整性扫描会将其视为 INVALID/EMPTY，不参与回滚。

