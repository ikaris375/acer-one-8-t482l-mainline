# Acer One 8 T482L Mainline Kernel Porting Log

## Hardware & Base Info
- **Device:** Acer One 8 T482L (`MT6761`, quad-core Cortex-A53)
- **Mainline Base:** `Helio-P22/linux-mainline` (`mt6765` branch, Linux `6.5.0-rc3`)
- **Stock Hardware Map (from `stock-t482l.dts` & working 4.9 bring-up):**
  - **RAM:** `0x40000000` (`memory` filled by LK bootloader)
  - **Ramoops / pstore:** `0x47c90000`, size `0xe0000` (`console_size=0x40000`, `pmsg_size=0x10000`)
  - **PMIC:** `MT6357` via `pwrap@1000d000`
  - **Sub-PMIC / Charger / Flash:** `MT6370` on `i2c5` (`0x34`), IRQ GPIO 3
  - **Display:** `ILI9881C` (`800x1280` MIPI DSI) + `DISP_PWM0` (GPIO 43)
  - **Touchscreen:** Silead `GSLx680` (`G863_8_DFL_PG`) on `i2c0` (`0x40`)
  - **Cameras:** Rear `ov8858_mipi_raw`, Front `gc2385_mipi_raw` (`0x6e`)
  - **Boot Header:** Android boot header v2 (`--pagesize 2048 --base 0x40000000 --kernel_offset 0x00080000 --ramdisk_offset 0x11b00000 --tags_offset 0x07880000 --dtb_offset 0x07880000`), LK expects `DT_TABLE` (`0xd7b7ab1e`) or raw DTB via `--dtb`.

---

## Milestone 1: Initial Mainline Tree & DTS Bring-Up
- Cloned `Helio-P22/linux-mainline` (`mt6765` branch, Linux `6.5.0-rc3`).
- Added `arch/arm64/boot/dts/mediatek/mt6761-acer-t482l.dts` (4x Cortex-A53, `ramoops@47c90000`, `pwrap`, `mt6357`, `mt6370` charger + flashlight, `mmc0`/`mmc1`, `uart0`, `usb2`, and LK `scp`/`gpio` quirks).
- Added `arch/arm64/configs/acer_t482l_defconfig` based on `mt6765_defconfig`.
- Added `build.sh` and `.github/workflows/kernel.yml` to build `Image.gz` + `mt6761-acer-t482l.dtb` automatically.
