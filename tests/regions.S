// All instances touch the same virtual addresses. Markers select the test.
.text
.global _start
.macro check op, expected
    mov x0,#\op
    svc #4
    cmp x0,#\expected
    b.ne fail
.endm
_start:
    check 63,0
    mov x0,#3
    svc #4
    mov x19,x0
    // Same demand-paged GC address in three processes, reused over three rounds.
    mov x23,#0x81200000
    ldur x1,[x23,#-8]
    cbnz x1,fail
    stur x19,[x23,#-8]
    mov x20,#0x84000000
    mov x21,#0x84200000
    check 32,1
    ldr x1,[x20]
    ldur x2,[x21,#-8]
    orr x1,x1,x2
    cbnz x1,fail
    str x19,[x20]
    stur x19,[x21,#-8]
    str x19,[x21]
    cmp x19,#1
    b.ne small
    check 62,1
    check 63,32
    mov x22,#0x88000000
    stur x19,[x22,#-8]
    b wait
small:
    cmp x19,#2
    b.ne wait
.if extents >= 70
    check 62,1
    check 63,32
    check 32,1
.else
    check 62,0
    check 63,2
.endif
wait:
    mov x0,#3
    svc #4
    ldur x1,[x23,#-8]
    cmp x1,x19
    b.ne fail
    ldr x1,[x20]
    cmp x1,x19
    b.ne fail
    ldur x1,[x21,#-8]
    cmp x1,x19
    b.ne fail
    ldr x1,[x21]
    cmp x1,x19
    b.ne fail
    cmp x19,#1
    b.ne shrink
    ldur x1,[x22,#-8]
    cmp x1,x19
    b.ne fail
shrink:
    check 31,1
    check 63,1
    cmp x19,#3
    b.eq fault
    check 32,1
    ldr x1,[x21]
    cbnz x1,fail
    ldr x1,[x20]
    cmp x1,x19
    b.ne fail
    svc #0
fault:
    mov x0,#3
    svc #4
    ldr x1,[x21]
    svc #0
fail:
    b fail
