#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
for name in vkm-amd vkm-format vkm-pages vkm-extents pci gpu-accounting vkm-lifecycle vkm-catalog; do
    cc -std=c11 -pthread -Wall -Wextra -Werror -O2 -fsanitize=undefined \
        -fno-sanitize-recover=undefined "tests/$name.c" -o "build/$name"
    if test "$name" != vkm-catalog; then "build/$name"; fi
done
python3 tests/panic-validator.py
python3 tests/kernel-manifest.py
python3 tests/vkm-pack.py
python3 tests/vkm-auth.py
echo "VKM host tests passed"
