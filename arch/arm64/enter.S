#include "layout.h"
// Dynamic EL0 entry and vectors. x0=handle, x1=virtual timer ticks.
// EL1 stack stays private. Its top holds the caller's registers and VBAR.
.text
.balign 2048
.Lvectors:
.rept 8
    b .Lpanic
    .balign 128
.endr
    b .Lsync
    .balign 128
    b .Lirq
    .balign 128
.rept 6
    b .Lpanic
    .balign 128
.endr
.Lpanic:
    wfe
    b .Lpanic

.macro invalidate
    dsb ishst
    tlbi vmalle1
    dsb ish
    isb
.endm

// Save the full AdvSIMD bank including the upper halves and user TLS.
// EL1 stack offsets 128..663 and EL0 context offsets 320..855.
.macro store_ext base, offset
.irp r,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    str q\r,[\base,#(\offset+16*\r)]
.endr
    mrs x7,fpcr
    mrs x8,fpsr
    mrs x9,tpidr_el0
    str x7,[\base,#(\offset+512)]
    str x8,[\base,#(\offset+520)]
    str x9,[\base,#(\offset+528)]
.endm
.macro load_ext base, offset
    ldr x7,[\base,#(\offset+512)]
    ldr x8,[\base,#(\offset+520)]
    ldr x9,[\base,#(\offset+528)]
    msr fpcr,x7
    msr fpsr,x8
    msr tpidr_el0,x9
.irp r,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    ldr q\r,[\base,#(\offset+16*\r)]
.endr
.endm

.global virel_i64_2_resume
.type virel_i64_2_resume,%function
virel_i64_2_resume:
.Lresume:
    cmp x0,#0
    b.le .Lbad
    cbz x1,.Lbad
    lsr x2,x1,#31
    cbnz x2,.Lbad
    // Same validated direct-mapped cache used by the C task lookup.
    // CPU0 does not mutate it while any dispatched context is running.
    mov x2,#0x45410000
    and x3,x0,#4095
    ldr x2,[x2,x3,lsl #3]
    cbz x2,.Lslow
    add x4,x2,#8192
    ldr x5,[x4,#296]
    cmp x0,x5
    b.eq .Lenter
.Lslow:
    mov x2,#ACTIVE_HEAD
    ldr x2,[x2]
.Lfind:
    cbz x2,.Lbad
    add x4,x2,#8192
    ldr x5,[x4,#296]
    cmp x0,x5
    b.eq .Lenter
    ldr x2,[x4,#960]
    b .Lfind
.Lbad:
    mov x0,#-1
    ret
.Lenter:
    ldr x5,[x4,#288]
    cbnz x5,.Lbad
    ldr x5,[x4,#304]
    cbnz x5,.Lbad
    mrs x7,daif
    msr daifset,#15
    sub sp,sp,#672
    str x7,[sp,#120]
    mrs x7,cpacr_el1
    str x7,[sp,#664]
    orr x7,x7,#(3<<20)
    msr cpacr_el1,x7
    isb
    store_ext sp,128
    load_ext x4,320
    clrex
    stp x19,x20,[sp]
    stp x21,x22,[sp,#16]
    stp x23,x24,[sp,#32]
    stp x25,x26,[sp,#48]
    stp x27,x28,[sp,#64]
    stp x29,x30,[sp,#80]
    mrs x6,vbar_el1
    stp x4,x6,[sp,#96]
    adr x6,.Lvectors
    msr vbar_el1,x6
    mrs x6,ttbr0_el1
    str x6,[x4,#984]
    ldr x2,[x4,#968]
    msr ttbr0_el1,x2
    invalidate
    ic iallu
    dsb ish
    isb
    mov x30,x4
    ldr x5,[x30,#248]
    msr sp_el0,x5
    ldp x5,x6,[x30,#256]
    msr elr_el1,x5
    msr spsr_el1,x6
    msr cntv_tval_el0,x1
    mov x1,#1
    msr cntv_ctl_el0,x1
    isb
.irp r,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30
    ldr x\r,[x30,#(8*\r)]
.endr
    eret
.macro save
    str x30,[sp,#112]
    ldr x30,[sp,#96]
.irp r,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29
    str x\r,[x30,#(8*\r)]
.endr
    ldr x2,[sp,#112]
    mrs x3,sp_el0
    stp x2,x3,[x30,#240]
    mrs x2,elr_el1
    mrs x3,spsr_el1
    stp x2,x3,[x30,#256]
    clrex
    store_ext x30,320
    load_ext sp,128
    ldr x7,[sp,#664]
    msr cpacr_el1,x7
    isb
.endm
.Lirq:
    save
    mrs x2,icc_iar1_el1
    msr cntv_ctl_el0,xzr
    isb
    cmp x2,#1023
    b.eq .Ltick
    dsb sy
    msr icc_eoir1_el1,x2
.Ltick:
    mov x0,#1
    mov x1,#0
    b .Lreport
.Lsync:
    save
    msr cntv_ctl_el0,xzr
    isb
    mrs x2,esr_el1
    lsr x1,x2,#26
    cmp x1,#21
    b.ne .Lfault
    and x2,x2,#65535
    ldr x1,[x30]
    cbz x2,.Lexit
    cmp x2,#1
    b.eq .Lbyte
    cmp x2,#2
    b.eq .Lyield
    cmp x2,#3
    b.eq .Lrequest
    cmp x2,#5
    b.eq .Lthread
    cmp x2,#4
    b.ne .Lfault
    str x2,[x30,#304]
    mov x0,#6
    b .Lreport
.Lthread:
    str x2,[x30,#304]
    mov x0,#7
    b .Lreport
.Lrequest:
    mov x0,#5
    b .Lreport
.Lyield:
    mov x0,#2
    b .Lreport
.Lbyte:
    and x1,x1,#255
    mov x0,#4
    b .Lreport
.Lexit:
    mov x0,#0
    b .Lterminal
.Lfault:
    mrs x2,esr_el1
    str x2,[x30,#880]
    mrs x2,far_el1
    str x2,[x30,#888]
    mov x0,#3
.Lterminal:
    mov x2,#1
    str x2,[x30,#288]
.Lreport:
    str x1,[x30,#280]
    ldr x2,[x30,#984]
    msr ttbr0_el1,x2
    invalidate
    ldr x2,[sp,#104]
    msr vbar_el1,x2
    ldp x19,x20,[sp]
    ldp x21,x22,[sp,#16]
    ldp x23,x24,[sp,#32]
    ldp x25,x26,[sp,#48]
    ldp x27,x28,[sp,#64]
    ldp x29,x30,[sp,#80]
    ldr x2,[sp,#120]
    add sp,sp,#672
    msr elr_el1,x30
    orr x2,x2,#1
    orr x2,x2,#4
    msr spsr_el1,x2
    eret
.size virel_i64_2_resume,.-virel_i64_2_resume

 #ifdef VEYRA_BOOT_SELFTEST
// Copy the self-test image into the private code extent, never map kernel text to EL0.
.global virel_u64_1_stageProbe
.type virel_u64_1_stageProbe,%function
virel_u64_1_stageProbe:
    adr x1,.Lpayload
    adr x2,.Lend
1:  ldr w3,[x1],#4
    str w3,[x0]
    dc cvau,x0
    add x0,x0,#4
    cmp x1,x2
    b.lo 1b
    dsb sy
    ic iallu
    dsb sy
    isb
    mov x0,#1
    ret
.size virel_u64_1_stageProbe,.-virel_u64_1_stageProbe
.Lpayload:
.incbin "build/probe.bin"
.Lend:
#endif

// QEMU virt PSCI. Secondary cores receive EL1 work descriptors for
// disjoint physical ranges or isolated EL0 contexts.
.global virel_u64_2_startCore
.type virel_u64_2_startCore,%function
virel_u64_2_startCore:
    mov x3,x1
    mov x1,x0
    adr x2,.Lsecondary
    mrs x4,mair_el1
    mrs x5,tcr_el1
    stp x4,x5,[x3,#16]
    mov x4,#0x45470000
    add x4,x4,x1,lsl #12
    mrs x5,sctlr_el1
    stp x4,x5,[x3,#32]
    mrs x4,vbar_el1
    str x4,[x3,#48]
    dc cvac,x3
    dsb sy
    mov x0,#3
    movk x0,#0xc400,lsl #16
    hvc #0
    cmp x0,#0
    cset x0,eq
    ret
.Lsecondary:
    msr daifset,#15
    ldp x4,x5,[x0,#16]
    msr mair_el1,x4
    msr tcr_el1,x5
    ldp x4,x5,[x0,#32]
    msr ttbr0_el1,x4
    msr ttbr1_el1,xzr
    ldr x4,[x0,#48]
    msr vbar_el1,x4
    dsb sy
    tlbi vmalle1
    dsb sy
    isb
    msr sctlr_el1,x5
    isb
    mrs x1,mpidr_el1
    and x1,x1,#255
    mov x2,#0x45480000
    add x2,x2,x1,lsl #14
    mov sp,x2
    mov x2,#0x080a0000
    add x2,x2,x1,lsl #17
    str wzr,[x2,#20]
1:  ldr w3,[x2,#20]
    tbnz w3,#2,1b
    add x2,x2,#16,lsl #12
    mov w3,#0x08000000
    str w3,[x2,#128]
    mov w4,#0x80808080
    str w4,[x2,#0x418]
    str w3,[x2,#256]
    dsb sy
    mov x3,#1
    msr icc_sre_el1,x3
    isb
    mov x4,#255
    msr icc_pmr_el1,x4
    msr icc_ctlr_el1,xzr
    msr cntv_ctl_el0,xzr
    msr icc_igrpen1_el1,x3
    isb
    str xzr,[x0,#40]
    str xzr,[x0,#48]
    mov x19,x0
    stlr x3,[x0]
    b .Lnotify
.LrunQueue:
    ldr x20,[x19,#16]
.LnextQueued:
    add x21,x20,#8192
    ldr x0,[x21,#296]
    ldr x1,[x21,#1096]
    bl .Lresume
    str x0,[x21,#1104]
    ldr x1,[x19,#40]
    add x1,x1,#1
    str x1,[x19,#40]
    ldr x20,[x21,#1088]
    cbnz x20,.LnextQueued
    mov x0,x19
    mov x1,#1
    stlr x1,[x0]
    b .Lnotify
.LrunUser:
    ldp x0,x1,[x19,#16]
    bl .Lresume
    str x0,[x19,#32]
    ldr x1,[x19,#40]
    add x1,x1,#1
    str x1,[x19,#40]
    mov x0,x19
    mov x1,#1
    stlr x1,[x0]
    b .Lnotify
.LwaitWork:
    wfe
    ldar x1,[x0]
    cmp x1,#4
    b.eq .LrunQueue
    cmp x1,#3
    b.eq .LrunUser
    cmp x1,#2
    b.ne .LwaitWork
    ldr x2,[x0,#8]
    add x3,x2,#512,lsl #12
.Lzero:
    stp xzr,xzr,[x2],#16
    cmp x2,x3
    b.lo .Lzero
    ldr x4,[x0,#56]
    add x4,x4,#1
    str x4,[x0,#56]
    mov x1,#1
    stlr x1,[x0]
.Lnotify:
    dsb ish
    sev
    b .LwaitWork
.size virel_u64_2_startCore,.-virel_u64_2_startCore

.global virel_u64_1_power
.type virel_u64_1_power,%function
virel_u64_1_power:
    cmp x0,#1
    b.hi 1f
    mov x1,#8
    movk x1,#0x8400,lsl #16
    add x0,x1,x0
    dsb sy
    hvc #0
1:  mov x0,#0
    ret
.size virel_u64_1_power,.-virel_u64_1_power
