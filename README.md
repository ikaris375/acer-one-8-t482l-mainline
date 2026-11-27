# Acer One 8 T482L Mainline Kernel (Linux 6.5+)

Experimental mainline Linux kernel port for the **Acer One 8 T482L** (`MT6761` / Helio A22), based on `Helio-P22/linux-mainline` (`mt6765`).

## Status
- **Milestone 1 (In Progress):** Initial `mt6761-acer-t482l.dts`, `acer_t482l_defconfig`, and CI build workflow (`Image.gz` + `mt6761-acer-t482l.dtb`).

## Build

```sh
CROSS_COMPILE=aarch64-linux-gnu- JOBS=10 ./build.sh
```

Outputs:
- `out/acer_t482l/arch/arm64/boot/Image.gz`
- `out/acer_t482l/arch/arm64/boot/dts/mediatek/mt6761-acer-t482l.dtb`

See [PORTING.md](PORTING.md) for the hardware map, milestones, and test logs.
