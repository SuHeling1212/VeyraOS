// A native child receives a reference to its parent's stack, writes there
// and into ordinary heap memory, then yields and verifies its private stack.
.text
.global _start
_start:
    sub sp,sp,#32
    str xzr,[sp]
    mov x0,#3
    svc #5
    cbnz x0,fail
    mov x0,#0x200000
    svc #5
    cbnz x0,fail
    mov x0,#(child-_start)
    mov x1,sp
    svc #5
    cbz x0,fail
    mov x20,x0
    add x0,x20,#16,lsl #12
    svc #4
    cmp x0,#1
    b.ne fail
    ldr x3,[sp]
    cmp x3,#71
    b.ne fail
    mov x4,#0x80600000
    ldr x3,[x4]
    cmp x3,#92
    b.ne fail
    add x0,x20,#16,lsl #12
    svc #4
    cbnz x0,fail
    mov x0,#(fault-_start)
    svc #5
    cbz x0,fail
    add x0,x0,#16,lsl #12
    svc #4
    cmp x0,#2
    b.ne fail
    svc #0
child:
    mov x3,sp
    sub x3,x3,#32
    cmp x3,x0
    b.eq fail
    mov x3,#71
    str x3,[x0]
    mov x4,#0x80600000
    mov x3,#92
    str x3,[x4]
    str x3,[sp,#-16]!
    svc #2
    ldr x4,[sp]
    cmp x4,#92
    b.ne fail
    svc #0
fault:
    // Below the thread's mapped stack.
    sub x0,sp,#257,lsl #12
    ldr x1,[x0]
    svc #0
fail:
    brk #1
