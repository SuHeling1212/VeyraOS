// Private, non-executable EL0 expansion at L2 slots 32..63. Native threads
// share the leader's table. Managed workers have a separate table.
#define REGION(s,n) WORD(SLOT(s)+8*(32+(n)))
#define EXTENT_OWNER(i) WORD(0x48040000UL+8*(i))
static void publishRegion(U root,U n,U descriptor) {
    REGION(root,n)=descriptor;
    for(U s=2;s<LIMIT;s++)
        if(WORD(CONTEXT(s)+872)==root && WORD(CONTEXT(s)+856)==SLOT(s))
            REGION(s,n)=descriptor;
}
// Only the primary invokes this, between batches with every EL0 task stopped.
U virel_u64_2_resizeRegion(U task,U op) {
    U root=taskSlot(task);
    if(!root || WORD(CONTEXT(root)+872) || op<30 || op>63) return 0;
    U old=0;
    while(old<32 && REGION(root,old)) old++;
    if(op==63) return old;
    U size=op-30;
    if(size==old) return 1;
    if(size>old) {
        // Reserve nothing until the entire request can be satisfied.
        U selected[32],count=0;
        for(U i=0;i<EXTENTS && count<size-old;i++)
            if(!EXTENT_OWNER(i)) selected[count++]=i;
        if(count!=size-old) return 0;
        for(U j=0;j<count;j++) {
            EXTENT_OWNER(selected[j])=root;
            clearExtent(POOL+BLOCK*selected[j],j);
        }
        joinCores();
        for(U j=0;j<count;j++)
            publishRegion(root,old+j,(POOL+BLOCK*selected[j])|0x745UL|(3UL<<53));
    } else {
        for(U n=size;n<old;n++) {
            U addr=REGION(root,n)&0x0000ffffffe00000UL;
            publishRegion(root,n,0);
            EXTENT_OWNER((addr-POOL)/BLOCK)=0;
        }
    }
    invalidate();
    return 1;
}

// Separate from the manually resizable process region. A managed worker owns
// its own GC state. Native threads use the leader's translation table.
U virel_u64_2_heapBlocks(U task,U op) {
    U s=taskSlot(task);
    if(!s||op<66||op>73) return 0;
    if(WORD(CONTEXT(s)+856)!=SLOT(s)) s=WORD(CONTEXT(s)+872);
    if(s<2||s>=LIMIT) return 0;
    U count=1;
    while(count<8 && WORD(SLOT(s)+8*(64+count))) count++;
    U want=op-65;
    if(want<=count) return count;
    U selected[7],found=0;
    for(U i=0;i<EXTENTS && found<want-count;i++)
        if(!EXTENT_OWNER(i)) selected[found++]=i;
    if(found!=want-count) return 0;
    for(U j=0;j<found;j++) {
        EXTENT_OWNER(selected[j])=s;
        clearExtent(POOL+BLOCK*selected[j],j);
    }
    joinCores();
    for(U j=0;j<found;j++)
        WORD(SLOT(s)+8*(64+count+j))=(POOL+BLOCK*selected[j])|0x745UL|(3UL<<53);
    invalidate();
    return want;
}

// Sparse EL0 window at 0x90000000. EL1 changes mappings only between batches.
// Context offsets 880/888 hold the last synchronous fault; 896 is the limit.
#define SPARSE(s,n) WORD(SLOT(s)+8*(128+(n)))
#define RESERVED_BLOCKS(s) WORD(CONTEXT(s)+896)
static void mapSparse(U root,U index,U pte) {
    SPARSE(root,index)=pte;
    for(U s=2;s<LIMIT;s++)
        if(WORD(CONTEXT(s)+872)==root && WORD(CONTEXT(s)+856)==SLOT(s))
            SPARSE(s,index)=pte;
}
U virel_u64_2_sparseRegion(U leader,U op) {
    U root=taskSlot(leader);
    if(!root || WORD(CONTEXT(root)+872) || op<200 || op>234) return 0;
    U old=RESERVED_BLOCKS(root);
    if(op==233) return old;
    if(op==234) {
        U count=0;
        for(U n=0;n<old;n++) if(SPARSE(root,n)) count++;
        return count;
    }
    U want=op-200;
    for(U n=want;n<old;n++) {
        if(!SPARSE(root,n)) continue;
        U addr=SPARSE(root,n)&0x0000ffffffe00000UL;
        mapSparse(root,n,0);
        EXTENT_OWNER((addr-POOL)/BLOCK)=0;
    }
    RESERVED_BLOCKS(root)=want;
    if(want<old) invalidate();
    return 1;
}
static U commitSparse(U root,U index) {
    if(!SPARSE(root,index)) {
        U i=0;
        while(i<EXTENTS && EXTENT_OWNER(i)) i++;
        if(i==EXTENTS) return 0;
        EXTENT_OWNER(i)=root;
        U ram=POOL+i*BLOCK;
        clearWords(ram,BLOCK);
        mapSparse(root,index,ram|0x745UL|(3UL<<53));
        invalidate();
    }
    return 1;
}
U virel_u64_1_pageFault(U task) {
    U s=taskSlot(task);
    if(!s) return 0;
    U ctx=CONTEXT(s),esr=WORD(ctx+880),addr=WORD(ctx+888);
    // L3 translation faults in the private runtime only. Native threads
    // use the leader's table; managed workers own independent GC pages.
    if(WORD(ctx+288) && (esr>>26)==0x24 && (esr&0x4bf)==7) {
        if(addr<0x80600000UL || addr>=0x81200000UL) {
            if(addr<0x88000000UL || addr>=0x88200000UL) return 0;
        }
        U owner=WORD(ctx+856)==SLOT(s)?s:WORD(ctx+872);
        if(owner<2 || owner>=LIMIT || WORD(ctx+856)!=SLOT(owner)) return 0;
        if(!runtimePage(owner,(addr-0x80000000UL)/BLOCK,(addr>>12)&511)) return 0;
        invalidate();
        WORD(ctx+288)=0;
        return 1;
    }
    // Lower-EL data abort, valid FAR, L2 translation fault only.
    if(!WORD(ctx+288) || (esr>>26)!=0x24 || (esr&0x4bf)!=6) return 0;
    if(addr<0x90000000UL || addr>=0x94000000UL) return 0;
    U root=WORD(ctx+872),index=(addr-0x90000000UL)/BLOCK;
    if(!root) root=s;
    if(root<2 || root>=LIMIT || index>=RESERVED_BLOCKS(root)) return 0;
    // Another core may have reported the very same missing extent in this batch.
    if(!commitSparse(root,index)) return 0;
    WORD(ctx+288)=0; // Resume at the interrupted instruction, with registers intact.
    return 1;
}
