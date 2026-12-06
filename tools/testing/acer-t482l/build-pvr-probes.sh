#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "Usage: $0 OUTPUT_DIR ANDROID_BIONIC_LIB_DIR" >&2
    exit 2
fi

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
output_dir=$1
bionic_dir=$2
compiler=${CROSS_COMPILE:-aarch64-linux-gnu-}gcc
mkdir -p -- "$output_dir"
flags=(-ffreestanding -fPIE -Wall -Wextra -Werror)
link_flags=(-nostdlib -pie -Wl,--export-dynamic
    -Wl,--dynamic-linker=/system/bin/linker64 -Wl,--allow-shlib-undefined)
runtime=("$bionic_dir/libc.so" "$bionic_dir/libdl.so")

"$compiler" "${flags[@]}" "${link_flags[@]}" -o "$output_dir/pvr-native-gralloc" \
    "$source_dir/pvr-native-gralloc.c" "$source_dir/pvr-gralloc-probe.c" \
    "$source_dir/pvr-ion-dma-heap.c" "${runtime[@]}"
"$compiler" "${flags[@]}" "${link_flags[@]}" -DPVR_SHARED_BUFFER_TEST \
    -o "$output_dir/pvr-egl-shared-buffer" "$source_dir/pvr-egl-smoke.c" \
    "$source_dir/pvr-egl-shared-buffer.c" "$source_dir/pvr-gralloc-probe.c" \
    "$source_dir/pvr-ion-dma-heap.c" "${runtime[@]}"
