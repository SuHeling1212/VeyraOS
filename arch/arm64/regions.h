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
        for(U i=0;i<83 && count<size-old;i++)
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
    for(U i=0;i<83 && found<want-count;i++)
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
