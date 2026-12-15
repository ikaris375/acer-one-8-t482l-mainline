# Acer One 8 T4-82L (`acer,t482l`) — ACK `android17-6.18-lts` Kernel Port

- **Base:** Google ACK `android17-6.18-lts` (`6.18.68`, commit `32ad3c73f569`)
- **Repository:** `https://github.com/ikaris375/acer-one-8-t482l-mainline` (branch `6.18`)
- **Source Reference:** `acer-kernel-mainline` (`6.5.0-rc3`)
- **Defconfig / Fragment:** `gki_defconfig` + `device/acer/t482l_mainline/configs/kconfigs/t482l_618.config`

---

## Ported Changes

### 1. Device Tree & Bindings (`6a5edb4cb`)
- **DTS / DTSI (`arch/arm64/boot/dts/mediatek/`):**
  - Added `mt6765.dtsi`, `mt6765-bl-quirks.dtsi`, `mt6370.dtsi`, `mt6761-acer-t482l-dtbo-stubs.dtsi`, and `mt6761-acer-t482l.dts`.
  - Added `dtb-$(CONFIG_ARCH_MEDIATEK) += mt6761-acer-t482l.dtb` to `arch/arm64/boot/dts/mediatek/Makefile`.
- **`dt-bindings` headers (`include/dt-bindings/`):**
  - Added `gce/mt6765-gce.h`, `memory/mediatek,mt6765-m4u.h`, `pinctrl/mediatek,mt6765-pinfunc.h`, `reset/mediatek,mt6765-resets.h`, and `power/mt6765-power.h`.

### 2. MT6765 / MT6761 Clocks (`6a5edb4cb`)
- **`include/dt-bindings/clock/mt6765-clk.h` & `drivers/clk/mediatek/clk-mt6765.c`:**
  - Appended `CLK_IFR_PMIC_AP` (`64`, `CLK_IFR_NR_CLK` bumped to `65`) and `GATE_IFR2(CLK_IFR_PMIC_AP, "ifr_pmic_ap", "axi_ck", 1)` without shifting upstream `CLK_IFR_*` IDs.

### 3. MT6765 / MT6761 Power Domains (`6a5edb4cb`)
- **`include/linux/soc/mediatek/infracfg.h`:**
  - Added `MT6765_TOP_AXI_PROT_EN_*` and `MT6765_SMI_COMMON_SMI_CLAMP_CAM` defines.
- **`drivers/pmdomain/mediatek/mt6765-pm-domains.h` & `mtk-pm-domains.c`:**
  - Ported `mt6765-pm-domains.h` from 6.5 `drivers/soc/mediatek/` to 6.18 `drivers/pmdomain/mediatek/` (`.bp_infracfg`/`.bp_smi` -> `.bp_cfg`, `BUS_PROT_WR(_IGN)(INFRA/SMI, ...)`, `MTK_SCPD_NO_POWER_OFF` -> `MTK_SCPD_ALWAYS_ON`).
  - Registered `mediatek,mt6761-power-controller` and `mediatek,mt6765-power-controller` in `mtk-pm-domains.c`.

### 4. Display Panel & PMIC Wake (`3b91e2400`)
- **`drivers/gpu/drm/panel/panel-ilitek-ili9881c.c`:**
  - Ported `acer_t482l_init[]`, `acer_t482l_default_mode`, `acer_t482l_desc` (`.lanes = 4`, `.dcs_backlight = true`), and `acer,t482l-ili9881c` compatible.
  - Added `lcd-backlight` LED classdev forwarding (`ili9881c_backlight_set` -> `ctx->panel.backlight` or DCS `MIPI_DCS_SET_DISPLAY_BRIGHTNESS`).
- **`drivers/mfd/mt6358-irq.c`:**
  - Removed `IRQCHIP_SKIP_SET_WAKE` and added `pmic_irq_set_wake` to propagate PMIC key wakeups to the PMIC wrapper IRQ (`chip->irq`).

---

## Build Verification

- Verified compilation on `gki_defconfig` + `t482l_618.config` (`ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-`):
  - `arch/arm64/boot/dts/mediatek/mt6761-acer-t482l.dtb`
  - `drivers/clk/mediatek/clk-mt6765.o`
  - `drivers/pmdomain/mediatek/mtk-pm-domains.o`
  - `drivers/gpu/drm/panel/panel-ilitek-ili9881c.o`
  - `drivers/mfd/mt6358-irq.o`

## Remaining (Post-Bringup / Hardware Stages)

- PowerVR Rogue GE8300 (`pvr-rogue` / `pvrsrvkm`) port to 6.18 (bringup uses `swiftshader` + `drmfb-composer` first).
- MT6761 CONNSYS (`mtk_combo` / `gen4m`) Wi-Fi & Bluetooth port to 6.18.
