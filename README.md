# Acer One 8 T4-82L Linux kernel

Experimental Linux 6.5 port for the **Acer One 8 T4-82L** tablet. The device uses the MediaTek MT6761 (Helio A22) and a PowerVR Rogue GE8300 GPU. The port is based on Linux `6.5.0-rc3` from the [Helio-P22 MediaTek kernel tree](https://gitlab.com/Helio-P22/linux-mainline).

## Port status

| Area | Verified on the tablet |
| --- | --- |
| Recovery | TWRP UI, 800×1280 display, calibrated touchscreen, and ADB. |
| PowerVR | Hardware GLES rendering, GPU interrupts, DMA-BUF sharing with MediaTek DRM, and native fence signaling. SurfaceFlinger used PowerVR to render the Android 16 boot animation. |
| Android 16 | The framework reached `sys.boot_completed=1` with the temporary default audio HAL. SystemUI and Launcher3 still need a stable on-screen session. |
| Audio | The default HAL lets Android continue booting. Physical audio remains unverified. |

Android graphics testing uses a permissive SELinux setup. General app acceleration and 32-bit graphics clients still need verification.

## Build

Install an AArch64 GCC cross-toolchain and the kernel build dependencies listed in the [GitHub Actions workflow](.github/workflows/kernel.yml), then run from the repository root:

```sh
CROSS_COMPILE=aarch64-linux-gnu- JOBS=10 ./build.sh
```

| Output | Path |
| --- | --- |
| Compressed kernel | `out/acer_t482l/arch/arm64/boot/Image.gz` |
| Device tree blob | `out/acer_t482l/arch/arm64/boot/dts/mediatek/mt6761-acer-t482l.dtb` |

The device tree is [`mt6761-acer-t482l.dts`](arch/arm64/boot/dts/mediatek/mt6761-acer-t482l.dts), and the build uses [`acer_t482l_defconfig`](arch/arm64/configs/acer_t482l_defconfig). The output files are kernel components for Android boot-image packaging. See [PORTING.md](PORTING.md) for the hardware map, boot parameters, test results, and rollback notes.

The [PowerVR test tools](tools/testing/acer-t482l/) include the userspace rendering and buffer-sharing probes and scripts for building the experimental graphics adapters. Their device-side dependencies are documented in the porting log.
