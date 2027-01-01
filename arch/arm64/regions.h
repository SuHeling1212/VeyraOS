// Private, non-executable EL0 expansion at L2 slots 32..63. Native threads
// share the leader's table. Managed workers have a separate table.
#define REGION(s,n) WORD(SLOT(s)+8*(32+(n)))

static void publishRegion(U root,U n,U descriptor) {
    REGION(root,n)=descriptor;
    EACH(s)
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
    if(!s) return 0;
    // Count 4 KiB pages. Include the four reserved context pages separately
    // from the shared image. GC data is a subset of private memory.

    if(op==246) return PRIVATE(s)+4+(WORD(CONTEXT(s)+856)==s);
    if(op==247) {
        U leader=WORD(CONTEXT(s)+872);
        if(!leader) leader=s;
        return 1+(WORD(CONTEXT(leader)+864)+4095)/4096;
    }
    if(op==248) {
        U total=0;
        for(U i=4;i<=8;i++) {
            U table=WORD(SLOT(s)+8*i);
            if(table) for(U j=0;j<512;j++) if(LEAF(table,j)) total++;
        }
        U dir=PHYS(WORD(ROOT(s)+32));
        if(dir) for(U j=0;j<512;j++) {
            U table=WORD(dir+j*8);
            if(table) for(U n=0;n<512;n++) if(LEAF(table,n)) total++;
        }
        return total;
    }

    U arg=WORD(CONTEXT(s)+8),end=WORD(CONTEXT(s)+16);
    if(WORD(CONTEXT(s)+856)!=SLOT(s)) s=WORD(CONTEXT(s)+872);
    if(!s) return 0;
    if(op==250) {
        if(!arg || arg>512) return 0;
        if(RESERVED(s)<arg) RESERVED(s)=arg;
        return RESERVED(s);
    }
    if(op==251) {
        // Only this address space, only whole pages. Preserve both boundary pages.
        if(arg<0xc0000000UL || arg>=end || end>0xc0000000UL+BLOCK*RESERVED(s)) return 0;
        U dir=PHYS(WORD(ROOT(s)+24)),freed=0;
        if(!dir) return 0;
        for(U pos=(arg+4095)&~4095UL; pos<(end&~4095UL);pos+=4096) {
            U table=WORD(dir+8*((pos>>21)&511));
            if(!table) { pos|=BLOCK-4096; continue; }
            U n=(pos>>12)&511,entry=LEAF(table,n);
            if(entry) { LEAF(table,n)=0; dropPage(PHYS(entry)); freed++; }
        }
        PRIVATE(s)-=freed;
        if(freed) invalidate();
        return freed;
    }
    U count=1;
    while(count<32 && WORD(SLOT(s)+8*(64+count))) count++;
    // Discard only whole pages above the collector's live high-water mark.
    // Keep the virtual reservation so later faults can repopulate zero pages.
    if(op>=0x40000000 && op<=0x40004000) {
        U first=op-0x40000000, freed=0;
        for(U i=first;i<count*512;i++) {
            U table=WORD(SLOT(s)+8*(64+i/512));
            if(!table) continue;
            U entry=LEAF(table,i%512);
            if(!entry) continue;
            LEAF(table,i%512)=0;
            dropPage(PHYS(entry));
            freed++;
        }
        PRIVATE(s)-=freed;
        if(freed) invalidate();
        return freed;
    }
    if(!(op>=66 && op<=73) && !(op>=301 && op<=332)) return 0;
    U want=op>=301?op-300:op-65;
    if(op==66 && RESERVED(s)>count) return RESERVED(s);
    if(want<=count) return count;
    for(U j=count;j<want;j++) {
        U table=takePage();
        if(!table) {
            for(U k=count;k<j;k++) {
                dropPage(PHYS(WORD(SLOT(s)+8*(64+k))));
                WORD(SLOT(s)+8*(64+k))=0;
            }
            return 0;
        }
        WORD(SLOT(s)+8*(64+j))=table|3;
    }
    PRIVATE(s)+=want-count;
    invalidate();
    return want;
}

// Sparse EL0 window at 0x90000000. EL1 changes mappings only between batches.
// Context offsets 880/888 hold the last synchronous fault; 896 is the limit.
#define SPARSE(s,n) WORD(SLOT(s)+8*(128+(n)))
#define RESERVED_BLOCKS(s) WORD(CONTEXT(s)+896)
static void mapSparse(U root,U index,U pte) {
    SPARSE(root,index)=pte;
    EACH(s)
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
    // Accept only lower-EL translation faults with valid addresses.
    if(WORD(ctx+288) && (esr>>26)==0x24 && (esr&0x4bc)==4 && (esr&3)!=0 &&
       addr>=0x80400000UL && addr<KERNEL_META_BASE) {
        U owner=WORD(ctx+856)==SLOT(s)?s:WORD(ctx+872);
        if(!owner || WORD(ctx+856)!=SLOT(owner)) return 0;
        U l2=(addr-0x80000000UL)/BLOCK,n=(addr>>12)&511;
        if(l2==64) l2=3;
        if(addr>=0xc0000000UL && addr<0x140000000UL) {
            if(addr<0x100000000UL && addr>=0xc0000000UL+BLOCK*RESERVED(owner)) return 0;
            if(addr>=0x122000000UL || !widePage(owner,addr)) return 0;
        } else if(l2==2 || addr>=5UL*512*BLOCK) {
            U thread=owner;
            if(l2!=2) {
                U dir=WORD(ROOT(owner)+8*(addr>>30));
                if(!dir) return 0;
                U entry=WORD(PHYS(dir)+8*(l2%512));
                if(!entry) return 0;
                thread=PHYS(entry)-12288;
            }
            if(n<256) return 0;
            if(!fillLeaf(thread,SLOT(thread)+12288,n)) return 0;
        } else if((l2>=3 && l2<=8) ||
                  (l2>=65 && l2<96 && WORD(SLOT(owner)+8*l2))) {
            if(!runtimePage(owner,l2,n)) return 0;
        } else goto sparse;
        publishFaultPage();
        WORD(ctx+288)=0;
        return 1;
    }
sparse:
    // Lower-EL data abort, valid FAR, L2 translation fault only.
    if(!WORD(ctx+288) || (esr>>26)!=0x24 || (esr&0x4bf)!=6) return 0;
    if(addr<0x90000000UL || addr>=0x94000000UL) return 0;
    U root=WORD(ctx+872),index=(addr-0x90000000UL)/BLOCK;
    if(!root) root=s;
    if(!root || index>=RESERVED_BLOCKS(root)) return 0;
    // Another core may have reported the very same missing extent in this batch.
    if(!commitSparse(root,index)) return 0;
    WORD(ctx+288)=0; // Resume at the interrupted instruction, with registers intact.
    return 1;
}

// Older elastic images used opcodes inside the byte IPC range. Match the
// allocator call site registers only for that ABI. New images use 250/251.
U virel_u64_1_legacyGrowth(U handle) {
    U s=taskSlot(handle);
    return s && !WORD(ROOT(s)+32) && WORD(CONTEXT(s)+24)==0x80900000UL &&
           WORD(CONTEXT(s)+40)==BLOCK;
}
