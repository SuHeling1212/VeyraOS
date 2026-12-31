#!/bin/sh
# Run from the repository root. Use the same harness with a second checkout.
set -eu
export VIRELC=${VIRELC:-"$PWD/../repo/virelc"}
base=${1:-.}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for path in arch kernel tasks tests tools drivers build.sh run.sh; do
    cp -R "$base/$path" "$tmp/"
done
(
cd "$tmp"
cat >tests/arena.vir <<'VIR'
for (benchLevel=1;benchLevel<=3;benchLevel++) {
    benchSize=256
    if benchLevel==2 { benchSize=2048 }
    if benchLevel==3 { benchSize=6144 }
    benchFrames=array.fill(benchSize,0)
    benchStart=native.clockMillis()
    for (benchA=0;benchA<benchSize;benchA++) {
        benchFrames[benchA]=native.frameAlloc()
        assert(benchFrames[benchA]!=0)
    }
    benchMid=native.clockMillis()
    for (benchB=0;benchB<benchSize;benchB++) {
        assert(native.frameFree(benchFrames[benchSize-1-benchB])==1)
    }
    benchEnd=native.clockMillis()
    io.println(benchSize)
    io.println(benchMid-benchStart)
    io.println(benchEnd-benchMid)
}
io.println("end benchmark")
VIR
sed -i 's/exec qemu-system-aarch64 /exec qemu-system-aarch64 -icount shift=3,align=off,sleep=off /' run.sh
OPT=2 VEYRA_TEST_ARENA=1 ./build.sh
VEYRA_CPUS=1 VEYRA_DISKLESS=1 python3 - <<'PY'
import signal,subprocess
with subprocess.Popen(['./run.sh'],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as vm:
    try:
        signal.signal(signal.SIGALRM,lambda *_:exit(1))
        signal.alarm(120)
        for line in vm.stdout:
            if line.strip()==b'K2 page isolation': break
        print('frames,alloc_sim_ms,free_sim_ms')
        for n in (256,2048,6144):
            assert int(vm.stdout.readline())==n
            print(n,int(vm.stdout.readline()),int(vm.stdout.readline()),sep=',')
        assert vm.stdout.readline().strip()==b'end benchmark'
    finally:
        signal.alarm(0)
        vm.terminate()
PY
)
