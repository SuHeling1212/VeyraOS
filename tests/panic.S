// Exercise the stack-independent EL1 fault reporter against the guard page.
.text
.global virel_u64_0_testFault
.type virel_u64_0_testFault,%function
virel_u64_0_testFault:
    mov x0,#0x40e00000
    ldr x0,[x0]
    ret
.size virel_u64_0_testFault,.-virel_u64_0_testFault
