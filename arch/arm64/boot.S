// The Virel runtime has established a stack. Take over privileged exceptions
// before enabling translation. Diagnostics require neither a stack nor a heap.
.text
.balign 2048
.LkernelVectors:
.rept 16
    b .Lpanic
    .balign 128
.endr
.Lpanic:
    msr daifset,#15
    mov x17,x30
    mov x10,#0x09000000
    adr x11,.Lmessage
1:  ldrb w12,[x11],#1
    cbz w12,2f
    bl .Lput
    b 1b
2:  mrs x13,esr_el1
    bl .Lhex
    mrs x13,elr_el1
    bl .Lhex
    mrs x13,far_el1
    bl .Lhex
    mrs x13,mpidr_el1
    bl .Lhex
    mrs x13,spsr_el1
    bl .Lhex
    mov x13,sp
    bl .Lhex
    mov x13,x17
    bl .Lhex
    mov w12,#10
    bl .Lput
3:  wfe
    b 3b
.Lhex:
    mov x15,x30
    mov w12,#32
    bl .Lput
    mov x14,#16
4:  ror x13,x13,#60
    and x12,x13,#15
    cmp x12,#10
    b.lo 5f
    add x12,x12,#7
5:  add x12,x12,#48
    bl .Lput
    subs x14,x14,#1
    b.ne 4b
    ret x15
.Lput:
    ldr w16,[x10,#24]
    tbnz w16,#5,.Lput
    str w12,[x10]
    ret
.Lmessage:
    .asciz "EL1 panic ESR ELR FAR MPIDR SPSR SP LR"
    .balign 4

.global virel_u64_0_earlyInit
.type virel_u64_0_earlyInit,%function
virel_u64_0_earlyInit:
    msr daifset,#15
    adr x1,.LkernelVectors
    msr vbar_el1,x1
    isb
    mrs x0,CurrentEL
    lsr x0,x0,#2
    ret
.size virel_u64_0_earlyInit,.-virel_u64_0_earlyInit
