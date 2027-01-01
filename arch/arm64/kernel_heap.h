// Shared EL1-only virtual arena, backed by the same physical 4 KiB pool as EL0.
// Called by the trusted primary kernel between EL0 batches. No implicit fault
// allocation yet: the runtime must commit a range before dereferencing it.
#define KERNEL_PAGE_PTE (0x707UL|(3UL<<53))
static int kernelSpan(U begin,U end) {
    if((begin|end)&4095 || begin>=end || begin<KERNEL_META_BASE || end>KERNEL_VA_END) return 0;
    // A single commit/discard never straddles the two distinct arenas.
    return (begin>>30)==((end-1)>>30);
}
static U kernelDirectoryCell(U addr) {
    U dir=PHYS(WORD(TABLES+8*(addr>>30)));
    return dir+8*((addr>>21)&511);
}
static U kernelLeafCell(U addr) {
    U table=WORD(kernelDirectoryCell(addr));
    if(!table) return 0;
    return PHYS(table)+8*((addr>>12)&511);
}
// A range can contain holes. Invalidate live mappings before reclaiming pages.
static void kernelDiscardRange(U begin,U end) {
    U changed=0;
    for(U a=begin;a<end;a+=4096) {
        U cell=kernelLeafCell(a);
        if(cell && (WORD(cell)&1)) { WORD(cell)=PHYS(WORD(cell)); changed=1; }
    }
    if(changed) invalidate();
    for(U a=begin;a<end;a+=4096) {
        U cell=kernelLeafCell(a);
        if(cell && WORD(cell)) { dropPage(PHYS(WORD(cell))); WORD(cell)=0; }
    }
    // Return empty level-3 tables as well, even on failed partial commits.
    for(U a=begin&~(BLOCK-1);a<end;a+=BLOCK) {
        U cell=kernelDirectoryCell(a),table=WORD(cell);
        if(!table) continue;
        U n=0;
        while(n<512 && !LEAF(table,n)) n++;
        if(n==512) { WORD(cell)=0; invalidate(); dropPage(PHYS(table)); }
    }
}
U virel_u64_2_kernelHeapCommit(U begin,U end) {
    if(!kernelSpan(begin,end)) return 0;
    // Reserve only uncommitted pages. Refuse overlaps without changing data.
    for(U a=begin;a<end;a+=4096) {
        U cell=kernelLeafCell(a);
        if(cell && WORD(cell)) return 0;
    }
    for(U a=begin;a<end;a+=4096) {
        U dir=kernelDirectoryCell(a);
        if(!WORD(dir)) {
            U table=takePage();
            if(!table) { kernelDiscardRange(begin,a); return 0; }
            WORD(dir)=table|3;
        }
        U p=takePage();
        if(!p) { kernelDiscardRange(begin,a+4096); return 0; }
        WORD(kernelLeafCell(a))=p|KERNEL_PAGE_PTE;
    }
    invalidate();
    return 1;
}
U virel_u64_2_kernelHeapDiscard(U begin,U end) {
    if(!kernelSpan(begin,end)) return 0;
    kernelDiscardRange(begin,end);
    return 1;
}
