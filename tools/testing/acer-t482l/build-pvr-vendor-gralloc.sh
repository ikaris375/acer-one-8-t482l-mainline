#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 4 ]]; then
    echo "Usage: $0 OUTPUT_DIR ANDROID_BIONIC_LIB_DIR STOCK_GRALLOC_SO STOCK_GRALLOC_EXTRA_SO" >&2
    exit 2
fi

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
output_dir=$1
bionic_dir=$2
stock_gralloc=$3
stock_extra=$4
compiler=${CROSS_COMPILE:-aarch64-linux-gnu-}gcc
mkdir -p -- "$output_dir"

"$compiler" -D_GNU_SOURCE -ffreestanding -fPIC -Wall -Wextra -Werror -shared -nostdlib \
    -Wl,-soname,libpvi.so -Wl,-z,defs -o "$output_dir/libpvi.so" \
    "$source_dir/pvr-ion-dma-heap.c" "$source_dir/pvr-ged-metadata.c" "$bionic_dir/libc.so"

python3 - "$stock_gralloc" "$stock_extra" "$output_dir" <<'PY'
import hashlib
import re
import subprocess
import sys
from pathlib import Path

stock_gralloc, stock_extra, output_dir = map(Path, sys.argv[1:])

def patch(original, output, libraries):
    data = original.read_bytes()
    dynamic = subprocess.check_output(["readelf", "-dW", str(original)], text=True)
    needed = re.findall(r"\(NEEDED\).*?\[([^]]+)\]", dynamic)
    for name in libraries:
        library = name.encode()
        if needed.count(name) != 1 or data.count(b"\0" + library + b"\0") != 1:
            raise SystemExit(f"Expected a unique dependency on {name} in {original}")
        replacement = b"libpvi.so".ljust(len(library), b"\0")
        data = data.replace(b"\0" + library + b"\0", b"\0" + replacement + b"\0")

    output.write_bytes(data)
    patched = subprocess.check_output(["readelf", "-dW", str(output)], text=True)
    names = re.findall(r"\(NEEDED\).*?\[([^]]+)\]", patched)
    if names != ["libpvi.so" if name in libraries else name for name in needed]:
        raise SystemExit(f"Unexpected patched dependencies in {output}")
    print(hashlib.sha256(data).hexdigest(), output)

patch(stock_gralloc, output_dir / "gralloc.mt6761.so", {"libion.so", "libion_mtk.so"})
patch(stock_extra, output_dir / "libgralloc_extra.so", {"libion.so", "libged.so"})
PY
