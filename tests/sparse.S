.text
.global _start
.macro check op, want
    mov x0,#\op
    svc #4
    cmp x0,#\want
    b.ne fail
.endm
_start:
    check 233,0
    check 232,1
    check 233,32
    check 234,0
    mov x0,#(worker-_start)
    svc #5
    cbz x0,fail
    mov x20,x0
    mov x21,#0x93e00000
    mov x22,#77
    str x22,[x21]
    add x0,x20,#16,lsl #12
    svc #4
    cmp x0,#1
    b.ne fail
    ldr x1,[x21,#8]
    cmp x1,#91
    b.ne fail
    ldr x1,[x21]
    cmp x1,#77
    b.ne fail
    check 234,1
    mov x23,#0x90000000
    ldr x1,[x23]
    cbnz x1,fail
    check 234,2
    check 201,1
    check 234,1
    check 232,1
    ldr x1,[x21]
    cbnz x1,fail
    check 200,1
    check 234,0
    mov x0,#75
    svc #1
    ldr x1,[x23]
    svc #0
worker:
    mov x1,#0x93e00000
    mov x2,#91
    str x2,[x1,#8]
    svc #0
fail:
    svc #0
