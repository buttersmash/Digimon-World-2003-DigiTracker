#!/bin/sh
# Run inside Ubuntu/WSL. Use system binutils unless a local toolchain is present.
set -eu
WORKSPACE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
export LD_LIBRARY_PATH="$WORKSPACE/tools/linux/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export PATH="$WORKSPACE/source/.venv/bin:$PATH"
cd "$WORKSPACE/source"
cross=mipsel-linux-gnu-
if [ -x "$WORKSPACE/tools/linux/usr/bin/mipsel-linux-gnu-as" ]; then
    cross="$WORKSPACE/tools/linux/usr/bin/mipsel-linux-gnu-"
fi
exec make VERSION=eu CROSS="$cross" CPP=cpp "$@"
