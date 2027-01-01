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
