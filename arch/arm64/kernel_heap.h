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
static U kernelCommit(U begin,U end,int emergency) {
    if(!kernelSpan(begin,end)) return 0;
    // Reserve only uncommitted pages. Refuse overlaps without changing data.
    for(U a=begin;a<end;a+=4096) {
        U cell=kernelLeafCell(a);
        if(cell && WORD(cell)) return 0;
    }
    for(U a=begin;a<end;a+=4096) {
        U dir=kernelDirectoryCell(a);
        if(!WORD(dir)) {
            U table=takeKernelPage(emergency);
            if(!table) { kernelDiscardRange(begin,a); return 0; }
            WORD(dir)=table|3;
        }
        U p=takeKernelPage(emergency);
        if(!p) { kernelDiscardRange(begin,a+4096); return 0; }
        WORD(kernelLeafCell(a))=p|KERNEL_PAGE_PTE;
    }
    invalidate();
    return 1;
}
U virel_u64_2_kernelHeapCommit(U begin,U end) {
    return kernelCommit(begin,end,0);
}
U virel_u64_2_kernelHeapDiscard(U begin,U end) {
    if(!kernelSpan(begin,end)) return 0;
    kernelDiscardRange(begin,end);
    return 1;
}

// Virel opt-in runtime ABI. Commit the heap and the worst-case GC worklist
// together: a collector must not be unable to trace the live heap on OOM.
// The initial control words in the low, pre-MMU area are initialized by Virel.
#define KERNEL_HEAP_CONTROL 0x43080000UL
#define KERNEL_MARK_BASE (KERNEL_META_BASE+0x02000000UL)
static U alignPage(U n) { return (n+4095)&~4095UL; }
static U bitmapLimit(U heapLimit) {
    U bytes=heapLimit-KERNEL_HEAP_BASE;
    return KERNEL_META_BASE+alignPage((bytes+63)/64);
}
static U markLimit(U heapLimit) {
    U bytes=heapLimit-KERNEL_HEAP_BASE;
    return KERNEL_MARK_BASE+alignPage(((bytes+23)/24)*8);
}
static int commitIfNeeded(U a,U b,int emergency) { return a==b||kernelCommit(a,b,emergency); }
static void discardIfNeeded(U a,U b) { if(a<b) kernelDiscardRange(a,b); }
static int tryKernelGrow(U old,U end,int emergency) {
    if(!commitIfNeeded(old,end,emergency)) return 0;
    if(!commitIfNeeded(bitmapLimit(old),bitmapLimit(end),emergency)) {
        discardIfNeeded(old,end); return 0;
    }
    if(!commitIfNeeded(markLimit(old),markLimit(end),emergency)) {
        discardIfNeeded(bitmapLimit(old),bitmapLimit(end));
        discardIfNeeded(old,end); return 0;
    }
    return 1;
}
U virel_u64_2_kernelHeapGrow(U old,U wanted) {
    if(old!=WORD(KERNEL_HEAP_CONTROL+8)||old<KERNEL_HEAP_BASE||old>=wanted||wanted>KERNEL_VA_END||(old&4095)) return 0;
    U hint=(wanted+BLOCK-1)&~(BLOCK-1);
    if(tryKernelGrow(old,hint,0)) return hint;
    U minimum=alignPage(wanted);
    if(tryKernelGrow(old,minimum,1)) return minimum;
    return 0;
}
U virel_u64_2_kernelHeapTrim(U live,U old) {
    if(old!=WORD(KERNEL_HEAP_CONTROL+8)||live<KERNEL_HEAP_BASE||live>old||old>KERNEL_VA_END||(old&4095)) return 0;
    U end=alignPage(live);
    discardIfNeeded(end,old);
    discardIfNeeded(bitmapLimit(end),bitmapLimit(old));
    discardIfNeeded(markLimit(end),markLimit(old));
    return end;
}

U virel_u64_0_kernelHeapPages(void) {
    U total=0;
    for(U slot=510;slot<=511;slot++) {
        U dir=PHYS(WORD(TABLES+8*slot));
        for(U i=0;i<512;i++) {
            U table=WORD(dir+8*i);
            if(!table) continue;
            total++; // dynamic level-3 table page
            for(U n=0;n<512;n++) if(LEAF(table,n)&1) total++;
        }
    }
    return total;
}
