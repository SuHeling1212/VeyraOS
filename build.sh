#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
vkm_flag=
if test "${VEYRA_VKM:-0}" = 1; then vkm_flag="-DVEYRA_VKM -mno-outline-atomics"; fi
ram=${VEYRA_RAM_MIB:-512}
# Both modes pass the complete acceptance matrix; automatic physical page
# management is the default, with the fixed legacy heap available explicitly.
el1_heap=${VEYRA_EL1_HEAP:-1}
case "$el1_heap" in 0|1) ;; *) echo "expected VEYRA_EL1_HEAP=0 or 1" >&2; exit 2;; esac
case "$ram" in *[!0-9]*|0*) exit 2;; esac
test "$ram" -ge 320 && test "$ram" -le 1024 && test $((ram%2)) = 0 || exit 2
# Only the suite's explicit boot fixture builds contain the diagnostic EL0 image.
boot_selftest=0
for enabled in "${VEYRA_TEST_BOOT:-0}" "${VEYRA_TEST_FIXTURE:-0}" "${VEYRA_TEST_ARENA:-0}" "${VEYRA_TEST_SMP:-0}" "${VEYRA_TEST_GC:-0}" "${VEYRA_PRESSURE:-0}" "${VEYRA_TEST_KERNEL_HEAP:-0}"; do
    if test "$enabled" = 1; then boot_selftest=1; fi
done
boot_source=kernel/main.vir
probe_flag=
if test "$boot_selftest" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    python3 tools/test_boot.py build/check/selftest_entry.vir
    boot_source=build/check/selftest_entry.vir
    "${VIRELC:-../repo/virelc}" --target arm64-el0 tests/selftest/client.vir -o build/probe.bin
    probe_flag=-DVEYRA_BOOT_SELFTEST
else
    rm -f build/probe.bin build/check/selftest_entry.vir build/check/selftest_scheduler.vir build/check/selftest_data.vir
fi
aarch64-linux-gnu-gcc $vkm_flag ${probe_flag:-} -DVEYRA_RAM_MIB="$ram" -c arch/arm64/enter.S -o build/enter.o
aarch64-linux-gnu-gcc $vkm_flag -DVEYRA_RAM_MIB="$ram" -c arch/arm64/boot.S -o build/boot.o
pressure_flag=
if test "${VEYRA_PRESSURE:-0}" = 1; then pressure_flag=-DTEST_PRESSURE; fi
heap_flag=
if test "$el1_heap" = 1; then heap_flag=-DVEYRA_EL1_HEAP; fi
reserve_flag=
if test "${VEYRA_TEST_KERNEL_HEAP:-0}" = 1; then reserve_flag=-DTEST_KERNEL_RESERVE; fi
graphdelete_flag=
if test "${VEYRA_TEST_GRAPH_DELETE:-0}" != 0; then graphdelete_flag=-DTEST_GRAPH_DELETE; fi
surface_flag=
if test "${VEYRA_TEST_SURFACE:-0}" = 1; then surface_flag=-DTEST_SURFACE; fi
aarch64-linux-gnu-gcc $vkm_flag ${graphdelete_flag:-} ${surface_flag:-} ${reserve_flag:-} ${heap_flag:-} ${pressure_flag:-} -DVEYRA_RAM_MIB="$ram" -c -O2 -ffreestanding -mgeneral-regs-only -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-stack-protector drivers/virt.c -o build/virt.o
entry=$boot_source
if test "${VEYRA_VKM_TEST:-0}" = 1; then
    test "${VEYRA_VKM:-0}" = 1 && test "$entry" = kernel/main.vir || exit 2
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed -i 's|// VKM test cycle|if moduleStatus==1 { assert(native.moduleCycle()==1); io.println("VKM rebound"); while native.inputEvent(1)!=281603825729537 { }; io.println("VKM key A received") }|' build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_PRESSURE:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed '/io.println("K2 page isolation")/r tests/pressure.vir' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_KERNEL_HEAP:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed -e '/assert(native.earlyInit()==1)/r tests/kernelheap_probe.vir' -e '/io.println("K15 recovery")/r tests/kernelheap.vir' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_LAUNCH_OOM:-0}" = 1; then
    test "$el1_heap" = 1
    mkdir -p build/check
    cp kernel/*.vir build/check/
    python3 tests/launch_oom_inject.py build/check/loader.vir
    sed '/assert(tree.relative(root,hardware,"serial")==screen)/r tests/launch_oom.vir' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_RETIRE_OOM:-0}" = 1; then
    test "$el1_heap" = 1
    mkdir -p build/check
    cp kernel/*.vir build/check/
    python3 tests/retire_oom_inject.py build/check/objects.vir
    sed '/assert(tree.relative(root,hardware,"serial")==screen)/r tests/retire_oom.vir' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_EXIT_OOM:-0}" = 1; then
    test "$el1_heap" = 1
    mkdir -p build/check
    cp kernel/*.vir build/check/
    python3 tests/exit_oom_inject.py build/check/loader.vir
    sed '/assert(tree.relative(root,hardware,"serial")==screen)/r tests/exit_sequence.vir' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_ASYNC_DISPATCH:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed -e '/^initialFocus=false/a overlapSeen=false' -e '/jobs.tick(registry,devices,console,screen,Persistent,byte<0)/a\    if not overlapSeen and native.overlapRefills()>0 { overlapSeen=true; io.println("async refill observed") }' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_SURFACE:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed '/^mountClasses(registry,tree,classes,bootstrap.manifest())/a\    assert(native.surfaceSelfTest()==1); io.println("surface native passed")' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_GC:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed "/io.println(\"K15 recovery\")/r tests/gc.vir" "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_GRAPH_DELETE:-0}" != 0; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    case "$VEYRA_TEST_GRAPH_DELETE" in 1|2|3|4) ;; *) exit 2;; esac
    sed -e "s/CASE_STAGE/$VEYRA_TEST_GRAPH_DELETE/g" tests/graph_delete.vir >build/check/graph_delete.vir
    sed '/io.println("K15 recovery")/r build/check/graph_delete.vir' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_GRAPH:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed "/io.println(\"K15 recovery\")/r tests/graph.vir" "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_ARENA:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed -e "/io.println(\"K2 page isolation\")/r tests/arena.vir" -e "/io.println(\"K3 object registry\")/r tests/registry.vir" "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_SMP:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed '/io.println("K2 page isolation")/r tests/cores.vir' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_PANIC:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed '/assert(native.boardInit/a native.testFault()' "$boot_source" >build/check/main.vir
    entry=build/check/main.vir
    aarch64-linux-gnu-gcc -c tests/panic.S -o build/panic.o
    aarch64-linux-gnu-objcopy -O binary -j .text build/panic.o build/panic.bin
fi
if test -n "${VEYRA_INIT_SLOT:-}${VEYRA_INIT_GRANTS:-}${VEYRA_INIT_NAMED_GRANTS:-}" || test "${VEYRA_INIT_FOREGROUND:-0}" != 0 || test "${VEYRA_INIT_GRAPHICS:-0}" != 0 || test "${VEYRA_INIT_CATALOG_ADMIN:-0}" != 0; then
    mkdir -p build/check
    if test "$entry" = kernel/main.vir; then cp kernel/*.vir build/check/; fi
    python3 tools/init.py "$entry"
    entry=build/check/main.vir
fi
if test -n "${VEYRA_CATALOG:-}"; then
    mkdir -p build/check
    if test "$entry" = kernel/main.vir; then cp kernel/*.vir build/check/; fi
    python3 tools/catalog.py "$entry"
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_FIXTURE:-0}" = 1; then
    mkdir -p build/check
    if test "$entry" = kernel/main.vir; then cp kernel/*.vir build/check/; fi
    python3 tests/fixture.py "$entry"
    entry=build/check/main.vir
fi
set -- --target arm64-virt-runtime "$entry" -o build/veyra.elf --native-object build/virt.o --native-object build/enter.o --native-object build/boot.o --mmu off --allow-hardware uart0 --opt-level "${OPT:-2}"
if test "${VEYRA_TEST_PANIC:-0}" = 1; then set -- "$@" --native-object build/panic.o; fi
if test "$el1_heap" = 1; then set -- "$@" --kernel-heap on; fi
"${VIRELC:-../repo/virelc}" "$@"
echo "$ram" >build/ram-mib
printf "%s\n" "${VEYRA_TEST_FIXTURE:-0}" >build/test-fixture
printf "%s\n" "$boot_selftest" >build/test-selfboot
echo "${VEYRA_VKM:-0}" >build/vkm-enabled
