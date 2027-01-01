#!/bin/bash
# Builds steamos/out/{lcufast,cabinet}.dll on macOS or Linux. Needs python3, curl; zig and wimlib are fetched into out/.
set -e
cd "$(dirname "$0")"; mkdir -p out; WV=1.14.4; W=out/wimlib-$WV
[ -x out/venv/bin/python ] || { python3 -m venv out/venv; out/venv/bin/pip -q install ziglang==0.17.1; }
[ -d $W ] || curl -sSfL https://wimlib.net/downloads/wimlib-$WV.tar.gz | tar xz -C out
CC=(out/venv/bin/python -m ziglang cc -target x86_64-windows-gnu -O2)
"${CC[@]}" -shared -s -o out/lcufast.dll lcufast.c
"${CC[@]}" -shared -s -D_GNU_SOURCE -I$W/include -I$W -o out/cabinet.dll cabinet/cab.c cabinet/rt.c \
  $W/src/{lzms_decompress,lzms_common,decompress_common,compress_common}.c cabinet/cabinet.def
"${CC[@]}" -o out/lcufast_bench.exe lcufast_bench.c -ldxguid
ls -l out/*.dll out/*.exe
