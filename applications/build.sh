#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/inspector
cp sdk/*.vir applications/inspector.vir build/inspector/
"${VIRELC:-../repo/virelc}" --target arm64-el0 build/inspector/inspector.vir -o build/inspector.bin --opt-level "${OPT:-2}"
