// Run two copies. The console supplies distinct markers to each.
.text
.global _start
_start:
    mrs x1,tpidr_el0
    cbnz x1,fail
    umov x1,v31.d[1]
    cbnz x1,fail
    mov x0,#3
    svc #4
    mov x19,x0
    msr tpidr_el0,x19
    dup v0.2d,x19
    dup v15.2d,x19
    dup v31.2d,x19
    lsl x20,x19,#22
    msr fpcr,x20
    msr fpsr,x19
    mov x0,#3
    svc #4
    mov x4,#64
again:
    svc #2
    mov x5,#65536
spin:
    subs x5,x5,#1
    b.ne spin
    mrs x6,tpidr_el0
    cmp x6,x19
    b.ne fail
    mrs x6,fpcr
    cmp x6,x20
    b.ne fail
    mrs x6,fpsr
    cmp x6,x19
    b.ne fail
    umov x6,v0.d[0]
    cmp x6,x19
    b.ne fail
    umov x6,v15.d[1]
    cmp x6,x19
    b.ne fail
    umov x6,v31.d[1]
    cmp x6,x19
    b.ne fail
    subs x4,x4,#1
    b.ne again
    svc #0
fail:
    brk #0
