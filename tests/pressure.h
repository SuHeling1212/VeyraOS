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
