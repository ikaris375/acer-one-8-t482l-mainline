#!/usr/bin/env bash
set -euo pipefail

root_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
out_dir=${OUT_DIR:-"${root_dir}/out/acer_t482l"}
release_dir=${RELEASE_DIR:-"${root_dir}/out/release"}
ramdisk=${BOOT_RAMDISK:-"${root_dir}/packaging/acer-t482l/android-ramdisk.img"}
cmdline_file=${BOOT_CMDLINE_FILE:-"${root_dir}/packaging/acer-t482l/cmdline.txt"}
kernel=${KERNEL_IMAGE:-"${out_dir}/arch/arm64/boot/Image.gz"}
dtb=${DEVICE_DTB:-"${out_dir}/arch/arm64/boot/dts/mediatek/mt6761-acer-t482l.dtb"}

for input in "$kernel" "$dtb" "$ramdisk" "$cmdline_file"; do
	if [[ ! -s "$input" ]]; then
		echo "Required boot image input is missing or empty: $input" >&2
		exit 1
	fi
done

if ! command -v mkbootimg >/dev/null 2>&1; then
	echo "mkbootimg is required (Ubuntu package: mkbootimg)" >&2
	exit 1
fi

cmdline=$(tr '\n' ' ' < "$cmdline_file" | sed 's/[[:space:]]*$//')
mkdir -p -- "$release_dir"

mkbootimg \
	--kernel "$kernel" \
	--ramdisk "$ramdisk" \
	--dtb "$dtb" \
	--cmdline "$cmdline" \
	--base 0x40000000 \
	--kernel_offset 0x00080000 \
	--ramdisk_offset 0x11b00000 \
	--tags_offset 0x07880000 \
	--dtb_offset 0x07880000 \
	--pagesize 2048 \
	--header_version 2 \
	-o "$release_dir/boot.img"

(cd -- "$release_dir" && sha256sum boot.img > boot.img.sha256)
printf 'Boot image: %s\n' "$release_dir/boot.img"
