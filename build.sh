#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ARCH="${ARCH:-arm64}"
DEFCONFIG="${DEFCONFIG:-acer_t482l_defconfig}"
OUT_DIR="${OUT_DIR:-${ROOT}/out/acer_t482l}"
CROSS_COMPILE="${CROSS_COMPILE:-aarch64-linux-gnu-}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || nproc)}"

make -C "${ROOT}" O="${OUT_DIR}" ARCH="${ARCH}" \
    CROSS_COMPILE="${CROSS_COMPILE}" "${DEFCONFIG}"

make -C "${ROOT}" O="${OUT_DIR}" ARCH="${ARCH}" \
    CROSS_COMPILE="${CROSS_COMPILE}" -j"${JOBS}" \
    Image.gz mediatek/mt6761-acer-t482l.dtb

printf "Kernel image: %s/arch/%s/boot/Image.gz\n" "${OUT_DIR}" "${ARCH}"
printf "DTB image:    %s/arch/%s/boot/dts/mediatek/mt6761-acer-t482l.dtb\n" "${OUT_DIR}" "${ARCH}"
