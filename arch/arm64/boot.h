// QEMU virt board. Called on core zero, before starting any secondary.
#define MMIO32(p) (*(volatile W *)(p))
#define UART 0x09000000UL
#define DIST 0x08000000UL
#define REDIST 0x080a0000UL
#define TIMER (1U<<27)
#define NX (3UL<<53)
static void kernelTables(void) {
    U low=TABLES+4096,ram=low+4096,uart=ram+4096,stack=uart+4096,gic=stack+4096;
    for(U p=TABLES;p<gic+3*4096;p+=8) WORD(p)=0;
    // Stable shared directory pages, inside the existing reserved table area.
    WORD(TABLES+510*8)=(TABLES+6*4096)|3;
    WORD(TABLES+511*8)=(TABLES+7*4096)|3;
    WORD(TABLES)=low|3;
    WORD(TABLES+8)=ram|3;
    WORD(low+8*(UART>>21))=uart|3;
    WORD(uart)=UART|NX|0x403;
    WORD(uart+16*8)=0x09010000UL|NX|0x483;
    WORD(ram+41*8)=0x45200000UL|NX|0x785;
    WORD(low+8*(DIST>>21))=gic|3;
    WORD(gic)=DIST|NX|0x403;
    for(U i=0;i<8;i++){
        U p=REDIST+i*65536;
        WORD(gic+((p>>12)&511)*8)=p|NX|0x403;
    }
    // Text is EL1 read-only. Stack, heap, GC metadata and tables are XN.
    for(U i=0;i<5;i++) WORD(ram+i*8)=(0x40000000UL+i*BLOCK)|0x785UL|(1UL<<54);
    WORD(ram+7*8)=stack|3;
    for(U i=256;i<512;i++) WORD(stack+8*i)=(0x40e00000UL+i*4096)|NX|0x707;
    for(U i=16;i<=40;i++)
        if(i<25 || (i>=32 && i<36) || i==40)
            WORD(ram+i*8)=(0x40000000UL+i*BLOCK)|NX|0x705;
    U ctl,attr=0xff04,control=(2UL<<32)|(2UL<<30)|(1UL<<23)|(25UL<<16)|(3UL<<12)|(1UL<<10)|(1UL<<8)|25;
    __asm__ volatile("mrs %0,sctlr_el1":"=r"(ctl));
    ctl|=(1UL<<19)|1;
    __asm__ volatile("msr mair_el1,%0; msr tcr_el1,%1; msr ttbr0_el1,%2; msr ttbr1_el1,xzr;"
                     "dsb sy; tlbi vmalle1; dsb ish; isb; msr sctlr_el1,%3; isb"
                     ::"r"(attr),"r"(control),"r"(TABLES),"r"(ctl):"memory");
}
static void startInterrupts(void) {
    MMIO32(DIST)=0x12;
    MMIO32(REDIST+20)=0;
    while(MMIO32(REDIST+20)&4) {}
    MMIO32(REDIST+65536+128)=TIMER;
    MMIO32(REDIST+65536+0x418)=0x80808080;
    MMIO32(REDIST+65536+256)=TIMER;
    __asm__ volatile("dsb sy; msr icc_sre_el1,%0; isb; msr icc_pmr_el1,%1;"
                     "msr icc_ctlr_el1,xzr; msr cntv_ctl_el0,xzr; msr icc_igrpen1_el1,%0; isb"
                     ::"r"(1UL),"r"(255UL):"memory");
}
U virel_u64_0_primary(void) {
    U id;
    __asm__ volatile("mrs %0,mpidr_el1":"=r"(id));
    return (id&0xffffff)==0;
}
// IRQs remain masked in EL1. WFI wakes for pending interrupts. Only this
// path acknowledges the UART, and EL0 has its own IRQ vector for preemption.
U virel_u64_2_waitIRQ(U ticks,U serial) {
    if(!ticks||ticks>0x7fffffff) return 0;
    __asm__ volatile("msr cntv_tval_el0,%0; msr cntv_ctl_el0,%1; isb"::"r"(ticks),"r"(1UL):"memory");
    if(serial) {
        MMIO32(DIST+0x84)=2;
        MMIO32(DIST+0x420)=0x80808080;
        MMIO32(DIST+0x104)=2;
        MMIO32(UART+0x38)=0x50;
    }
    U irq;
    do {
        __asm__ volatile("dsb sy; wfi; mrs %0,icc_iar1_el1":"=r"(irq)::"memory");
    } while(irq>=1020);
    __asm__ volatile("msr cntv_ctl_el0,xzr; isb":::"memory");
    if(serial) {
        MMIO32(UART+0x38)=0;
        MMIO32(DIST+0x184)=2;
        MMIO32(DIST+0x284)=2;
    }
    __asm__ volatile("dsb sy; msr icc_eoir1_el1,%0; isb"::"r"(irq):"memory");
    return irq;
}

// The host loader places the FDT in its own EL1-only read-only/XN block.
#define FDT 0x45200000UL
U virel_u64_1_fdtCell(U offset) {
    if(offset>1048572 || (offset&3)) return 0;
    return __builtin_bswap32(MMIO32(FDT+offset));
}
U virel_u64_1_fdtByte(U offset) {
    return offset<1048576?*(volatile B *)(FDT+offset):256;
}
U virel_u64_0_clockSeconds(void) {
    return MMIO32(0x09010000UL);
}
