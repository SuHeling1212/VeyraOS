// Test-only: exhaust actual non-reserved pages, exercise both allocation
// classes, verify the mapping is backed by reserve pages and fully recovered.
U virel_u64_0_kernelReserveSelfTest(void) {
    U base=virel_u64_0_poolUsed(),reserve=virel_u64_0_kernelReserveFree();
    if(!reserve) return 0;
    U head=0,p,n=0,ok=1;
    while((p=takePage())) { WORD(p)=head; head=p; n++; }
    if(!n || virel_u64_0_kernelReserveFree()!=reserve || runPages(4)) ok=0;
    U begin=KERNEL_MARK_BASE+0x10000000UL,end=begin+8192;
    if(kernelCommit(begin,end,0)) { ok=0; kernelDiscardRange(begin,end); }
    if(!kernelCommit(begin,end,1)) ok=0;
    else {
        if(virel_u64_0_kernelReserveFree()!=reserve-3) ok=0;
        WORD(begin)=123456; WORD(end-8)=654321;
        if(WORD(begin)!=123456||WORD(end-8)!=654321) ok=0;
        // Try more pages than the margin actually contains. Rollback must
        // preserve the original mapping and return every temporary page.
        if(kernelCommit(end,end+reserve*4096,1)) { ok=0; kernelDiscardRange(end,end+reserve*4096); }
        if(virel_u64_0_kernelReserveFree()!=reserve-3||WORD(begin)!=123456) ok=0;
        kernelDiscardRange(begin,end);
    }
    while(head) { p=head; head=WORD(p); dropPage(p); }
    if(virel_u64_0_poolUsed()!=base||virel_u64_0_kernelReserveFree()!=reserve) ok=0;
    return ok;
}


// Exercise overlapping/adjacent pages and rollback across L3 table boundaries.
U virel_u64_0_kernelEnsureSelfTest(void) {
    U base=virel_u64_0_poolUsed(),reserve=virel_u64_0_kernelReserveFree(),ok=1;
    U begin=KERNEL_MARK_BASE+0x18000000UL;
    if(!kernelCommit(begin,begin+4096,0)) return 0;
    if(!kernelCommit(begin+8192,begin+12288,0)) { kernelDiscardRange(begin,begin+12288); return 0; }
    WORD(begin)=0x12345678;
    WORD(begin+8192+4088)=0xabcdef;
    if(!kernelEnsureRange(begin,begin+12288,0)) ok=0;
    else {
        if(WORD(begin)!=0x12345678 || WORD(begin+8192+4088)!=0xabcdef || WORD(begin+4096)) ok=0;
        WORD(begin+4096)=77;
        if(!kernelEnsureRange(begin,begin+12288,0) || WORD(begin+4096)!=77) ok=0;
    }
    kernelDiscardRange(begin+4096,begin+8192);
    U head=0,p;
    while((p=takePage())) { WORD(p)=head; head=p; }
    U full=virel_u64_0_poolUsed(),end=begin+(reserve+16)*4096;
    if(kernelEnsureRange(begin,end,1)) { ok=0; kernelDiscardRange(begin+12288,end); }
    if(virel_u64_0_poolUsed()!=full || virel_u64_0_kernelReserveFree()!=reserve) ok=0;
    if(WORD(begin)!=0x12345678 || WORD(begin+8192+4088)!=0xabcdef) ok=0;
    U middle=kernelLeafCell(begin+4096);
    if(middle && WORD(middle)) ok=0;
    while(head) { p=head; head=WORD(p); dropPage(p); }
    if(!kernelEnsureRange(begin,begin+12288,0)||WORD(begin+4096)) ok=0;
    kernelDiscardRange(begin,end);
    return ok && virel_u64_0_poolUsed()==base && virel_u64_0_kernelReserveFree()==reserve;
}

// A test-only real physical pressure source. Keep the chain outside the
// compiled heap; release it after the allocator returns or throws.
#define TEST_HOLD_HEAD WORD(KERNEL_HEAP_CONTROL+512)
U virel_u64_0_kernelHoldNormal(void) {
    if(TEST_HOLD_HEAD) return 0;
    U p,n=0;
    while((p=takePage())) { WORD(p)=TEST_HOLD_HEAD; TEST_HOLD_HEAD=p; n++; }
    return n;
}
U virel_u64_0_kernelReleaseNormal(void) {
    U p,n=0;
    while((p=TEST_HOLD_HEAD)) { TEST_HOLD_HEAD=WORD(p); dropPage(p); n++; }
    return n;
}
