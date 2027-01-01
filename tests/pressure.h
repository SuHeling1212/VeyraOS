// Linked only into the allocator stress kernel. Children write a stack word
// and yield. They remain suspended until the allocator refuses another child.
extern U virel_i64_2_resume(U,U);
U virel_u64_0_usedPages(void) {
    return (POOL_BASE-0x40000000UL)/4096+virel_u64_0_poolUsed();
}
// A four-page context must fit even when its run crosses a bitmap word.
// This test runs before allocating any pressure-test task, using the real pool.
U virel_u64_0_crossWordRun(void) {
    U base=virel_u64_0_usedPages(),pages[61],count=0,ok=1;
    while(count<61) {
        U p=takePage();
        if(!p) { ok=0; break; }
        pages[count++]=p;
    }
    U run=count==61 ? runPages(4) : 0;
    if(!run || run!=pages[0]+61*4096) ok=0;
    if(run) freeRun(run,4);
    while(count) dropPage(pages[--count]);
    return ok && virel_u64_0_usedPages()==base;
}
// Exercise real kernel-only mappings, not an emulated counter or an increased
// fixed heap. The production runtime can later use this explicit commit ABI.
U virel_u64_0_kernelArenaSelfTest(void) {
    U baseline=virel_u64_0_poolUsed(),begin=KERNEL_HEAP_BASE,end=begin+20*1024*1024UL;
    if(virel_u64_2_kernelHeapCommit(begin-4096,begin+4096)) return 0;
    if(virel_u64_2_kernelHeapCommit(begin+1,begin+4096)) return 0;
    if(!virel_u64_2_kernelHeapCommit(begin,end)) return 0;
    if(virel_u64_0_poolUsed()<baseline+20*256) return 0;
    for(U a=begin;a<end;a+=4096) {
        if(WORD(a)||WORD(a+4088)) return 0;
        WORD(a)=a; WORD(a+4088)=~a;
    }
    if(virel_u64_2_kernelHeapCommit(begin,begin+4096)) return 0;
    for(U a=begin;a<end;a+=4096) if(WORD(a)!=a||WORD(a+4088)!=~a) return 0;
    if(!virel_u64_2_kernelHeapDiscard(begin+4096,begin+8192)) return 0;
    if(!virel_u64_2_kernelHeapCommit(begin+4096,begin+8192)) return 0;
    if(WORD(begin+4096)||WORD(begin+8184)) return 0;
    if(!virel_u64_2_kernelHeapCommit(KERNEL_META_BASE,KERNEL_META_BASE+4096)) return 0;
    WORD(KERNEL_META_BASE)=123;
    // An actual EL0 load from the mapped, EL1-only heap must fault. It may
    // not be mistaken for a user stack fault and must never gain a mapping.
    U task=createTask(0),slot=taskSlot(task),table=takePage(),code=takePage();
    if(!slot||!table||!code) return 0;
    ((volatile W*)code)[0]=0xd2c00fe0; // movz x0,#0x7f,lsl#32
    ((volatile W*)code)[1]=0xf2b80000; // movk x0,#0xc000,lsl#16
    ((volatile W*)code)[2]=0xf9400001; // ldr x1,[x0]
    ((volatile W*)code)[3]=0xd4000041; // svc #2 (must not be reached)
    LEAF(table,0)=code|CODE_PTE;
    WORD(slot)=table|3;
    WORD(CONTEXT(slot)+864)=16;
    __asm__ volatile("dc cvau,%0; dsb ish; ic iallu; dsb ish; isb"::"r"(code):"memory");
    U event;
    do { event=virel_i64_2_resume(task,10000000); } while(event==1);
    if(event!=3||virel_u64_1_pageFault(task)||!virel_u64_1_taskRelease(task)) return 0;
    if(WORD(begin)!=begin||WORD(KERNEL_META_BASE)!=123) return 0;
    if(!virel_u64_2_kernelHeapDiscard(begin,end)) return 0;
    if(!virel_u64_2_kernelHeapDiscard(KERNEL_META_BASE,KERNEL_META_BASE+4096)) return 0;
    if(virel_u64_0_poolUsed()!=baseline) return 0;
#if VEYRA_RAM_MIB == 320
    // A 1 GiB request cannot fit in this 320 MiB machine; partial mappings
    // and their table pages must be entirely rolled back on actual OOM.
    if(virel_u64_2_kernelHeapCommit(begin,KERNEL_VA_END)) return 0;
    if(virel_u64_0_poolUsed()!=baseline) return 0;
#endif
    return 1;
}
U virel_u64_1_pressure(U threads) {
    U base=virel_u64_0_usedPages(),parent=createTask(0),root=taskSlot(parent);
    U table=takePage(),code=takePage(),count=0;
    if(!root||!table||!code) return 0;
    // str xzr,[sp,#-16]! ; svc #2 ; b .-4
    ((volatile W*)code)[0]=0xf81f0fff;
    ((volatile W*)code)[1]=0xd4000041;
    ((volatile W*)code)[2]=0x17ffffff;
    LEAF(table,0)=code|CODE_PTE;
    WORD(root)=table|3;
    WORD(CONTEXT(root)+864)=12;
    WORD(CONTEXT(root)+304)=5;
    __asm__ volatile("dc cvau,%0; dsb ish; ic iallu; dsb ish; isb"::"r"(code):"memory");
    for(;;) {
        U h=threads?virel_u64_2_threadCreate(parent,parent):createTask(root);
        if(!h) break;
        U event;
        do { event=virel_i64_2_resume(h,10000000); } while(event==1);
        if(event!=3) return 0;
        if(!virel_u64_1_pageFault(h)) {
            if(!virel_u64_1_taskRelease(h)) return 0;
            break;
        }
        do { event=virel_i64_2_resume(h,10000000); } while(event==1);
        if(event!=2) return 0;
        count++;
    }
    U peak=virel_u64_0_usedPages();
    while(WORD(ACTIVE_HEAD)!=root)
        if(!virel_u64_1_taskRelease(WORD(CONTEXT(WORD(ACTIVE_HEAD))+296))) return 0;
    if(!virel_u64_1_taskRelease(parent)||base!=virel_u64_0_usedPages()) return 0;
    U h=createTask(0);
    if(!h||!virel_u64_1_taskRelease(h)||base!=virel_u64_0_usedPages()) return 0;
    return count*1000000+peak;
}
