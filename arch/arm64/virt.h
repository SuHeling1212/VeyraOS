// EL1 only. Virel virt ABI, 128 MiB single-core configuration.
#define TABLES 0x45000000UL
#define CODE 0x44800000UL
#define BLOCK (2UL<<20)
#define SLOT(n) (TABLES+0x20000UL+16384UL*(n))
#define WORD(at) (*(volatile U *)(at))
static void invalidate(void) {
    __asm__ volatile("dsb ishst; tlbi vmalle1; dsb ish; isb" ::: "memory");
}
U virel_u64_0_boardInit(void) {
    // EL1-only MMIO and non-executable staging mappings.
    WORD(TABLES+4096+80*8)=0x0a000401UL|(3UL<<53);
    for(U i=0;i<3;i++)
        WORD(TABLES+8192+(36+i)*8)=(CODE+i*BLOCK)|0x705UL|(3UL<<53);
    invalidate();
    return 1;
}
static U taskSlot(U handle) {
    if(handle>0x3fffffffffffffffUL) return 0;
    for(U slot=2;slot<5;slot++)
        if(handle && WORD(SLOT(slot)+8192+296)==handle*2+1) return slot;
    return 0;
}
static void install(U slot,U page) {
    // Call only between resume operations with all EL0 mappings detached.
    WORD(SLOT(slot))=0;
    invalidate();
    WORD(SLOT(slot))=page|0x7c5UL|(1UL<<53);
    invalidate();
    __asm__ volatile("ic iallu; dsb sy; isb" ::: "memory");
}

// The context layout is shared with the EL1 exception trampoline.
// Scheduler calls these with no active user page table on the single core.
#define CONTEXT(s) (SLOT(s)+8192)
#define SERIAL WORD(TABLES+0x12008)
#define FRAME_ID(i) WORD(TABLES+0x40000+8*(i))
#define GRANT(s,n) WORD(SLOT(s)+4096+8*(n))
static void clearWords(U addr,U size) {
    for(U off=0;off<size;off+=8) WORD(addr+off)=0;
}
U virel_u64_0_taskCreate(void) {
    for(U s=2;s<5;s++) {
        U ctx=CONTEXT(s);
        if(WORD(ctx+296)) continue;
        if(SERIAL>=0x7ffffffffffffffcUL) return 0;
        U ram=s==2?0x41000000:s==3?0x45200000:0x43200000;
        clearWords(ram,7*BLOCK);
        clearWords(ctx,312);
        clearWords(SLOT(s)+4096,4096);
        WORD(ctx+248)=0x805fffd0;
        WORD(ctx+256)=0x80000000;
        WORD(ctx+264)=0x340;
        SERIAL+=2;
        WORD(ctx+296)=SERIAL+1;
        return SERIAL/2;
    }
    return 0;
}
U virel_u64_1_taskRelease(U handle) {
    U slot=taskSlot(handle);
    if(!slot) return 0;
    clearWords(SLOT(slot)+4096,4096);
    install(slot,0x40200000UL);
    clearWords(CONTEXT(slot),312);
    return 1;
}
static U page(U index) { return TABLES+0x100000+4096*index; }
static U descriptor(U index) { return page(index)|0x747UL|(3UL<<53); }
U virel_u64_0_frameAlloc(void) {
    for(U i=0;i<256;i++) if(!FRAME_ID(i)) {
        if(FRAME_ID(256)==~0UL) return 0;
        clearWords(page(i),4096);
        FRAME_ID(i)=++FRAME_ID(256);
        return FRAME_ID(i);
    }
    return 0;
}
U virel_u64_3_frameMap(U task,U n,U id) {
    U slot=taskSlot(task);
    if(!slot||!n||n>256||!id||GRANT(slot,n)) return 0;
    for(U i=0;i<256;i++) if(FRAME_ID(i)==id) {
        GRANT(slot,n)=descriptor(i);
        invalidate();
        return 1;
    }
    return 0;
}
U virel_u64_2_frameUnmap(U task,U n) {
    U slot=taskSlot(task);
    if(!slot||!n||n>256||!GRANT(slot,n)) return 0;
    GRANT(slot,n)=0;
    invalidate();
    return 1;
}
U virel_u64_1_frameFree(U id) {
    if(!id) return 0;
    for(U i=0;i<256;i++) if(FRAME_ID(i)==id) {
        for(U s=2;s<5;s++) for(U n=1;n<=256;n++)
            if(GRANT(s,n)==descriptor(i)) GRANT(s,n)=0;
        invalidate();
        FRAME_ID(i)=0;
        return 1;
    }
    return 0;
}
