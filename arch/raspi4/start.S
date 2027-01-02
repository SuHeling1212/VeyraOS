// Firmware and QEMU raw-image entry: x0 is the FDT pointer.
// Secondary cores remain parked until a real BCM2711 SMP backend exists.
.section .text.boot,"ax"
.global _start
_start:
    msr daifset,#15
    mrs x1,mpidr_el1
    and x1,x1,#0xff
    cbnz x1,.Lpark
    mov x19,x0
    mrs x1,CurrentEL
    cmp x1,#8
    b.eq .LfromEL2
    cmp x1,#4
    b.ne .Lpark
    b .Lel1
.LfromEL2:
    mov x1,#(1<<31)
    msr hcr_el2,x1
    mov x1,#3
    msr cnthctl_el2,x1
    msr cntvoff_el2,xzr
    msr cptr_el2,xzr
    mov x1,#0x3c5
    msr spsr_el2,x1
    adr x1,.Lel1
    msr elr_el2,x1
    eret
.Lel1:
    msr spsel,#1
    mov x1,#0x80000
    mov sp,x1
    adr x1,.LearlyVectors
    msr vbar_el1,x1
    isb
    mov x0,x19
    bl pi_boot
.Lpark:
    wfe
    b .Lpark

 .balign 2048
.LearlyVectors:
.rept 16
    b .Lpark
    .balign 128
.endr

.section .rodata.payload,"a"
.balign 16
.global pi_payload_start,pi_payload_end
pi_payload_start:
.incbin "build/raspi4/payload.bin"
pi_payload_end:
