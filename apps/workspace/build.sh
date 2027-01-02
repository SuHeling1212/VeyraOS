#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/workspace
cp sdk/*.vir apps/workspace/main.vir build/workspace/
"${VIRELC:-../repo/virelc}" --target arm64-el0 build/workspace/main.vir -o build/workspace.bin --opt-level "${OPT:-2}"
