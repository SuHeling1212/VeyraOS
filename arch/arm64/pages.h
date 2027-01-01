// CPU0 only, between EL0 batches. Split physical extents on demand and
// return empty ones to the common pool. Each extent has an 8-word bitmap.
#define EXTENT_OWNER(i) WORD(0x45440000UL+8*(i))
#define SPLIT 0xffffUL
#define USED(i,w) WORD(0x45590000UL+64*(i)+8*(w))
#define PHYS(x) ((x)&0x0000fffffffff000UL)
#define LEAF(t,n) WORD(PHYS(t)+8*(n))
#define DATA_PTE (0x747UL|(3UL<<53))
#define CODE_PTE (0x7c7UL|(1UL<<53))
#define PRIVATE(s) WORD(CONTEXT(s)+904)
_Static_assert(0x45590000UL+64*EXTENTS <= POOL_BASE,"page metadata overlap");

// Snapshot of the physical pool, only after all EL0 batches are joined.
// Reserved kernel bytes are intentionally excluded; whole-block allocations
// count as 512 pages and split blocks count their live bits.
U virel_u64_0_poolUsed(void) {
    U total=0;
    for(U i=0;i<EXTENTS;i++) {
        if(EXTENT_OWNER(i)==SPLIT || EXTENT_OWNER(i)==KERNEL_RESERVE_OWNER) {
            for(U w=0;w<8;w++) {
                U bits=USED(i,w);
                while(bits) { total++; bits&=bits-1; }
            }
        } else if(EXTENT_OWNER(i)) total+=512;
    }
    return total;
}
U virel_u64_0_poolCapacity(void) { return EXTENTS*512; }

static U takeSplitPage(U i) {
    for(U w=0;w<8;w++) {
        U bits=~USED(i,w);
        if(!bits) continue;
        U bit=__builtin_ctzl(bits);
        USED(i,w)|=1UL<<bit;
        U addr=POOL+i*BLOCK+4096*(64*w+bit);
        clearWords(addr,4096);
        return addr;
    }
    return 0;
}
static U takePage(void) {
    U freeBlock=EXTENTS;
    for(U i=0;i<EXTENTS;i++) {
        if(!EXTENT_OWNER(i) && freeBlock==EXTENTS) freeBlock=i;
        if(EXTENT_OWNER(i)!=SPLIT) continue;
        U p=takeSplitPage(i);
        if(p) return p;
    }
    if(freeBlock==EXTENTS) return 0;
    EXTENT_OWNER(freeBlock)=SPLIT;
    return takeSplitPage(freeBlock);
}
// Only kernel virtual mappings may draw from the emergency margin. Regular
// pages always win; process creation, frames and user faults never consume it.
static U takeKernelPage(int emergency) {
    U p=takePage();
    if(p || !emergency) return p;
    for(U i=EXTENTS-KERNEL_RESERVE_EXTENTS;i<EXTENTS;i++) {
        p=takeSplitPage(i);
        if(p) return p;
    }
    return 0;
}
U virel_u64_0_kernelReserveFree(void) {
    U free=0;
    for(U i=EXTENTS-KERNEL_RESERVE_EXTENTS;i<EXTENTS;i++)
        for(U w=0;w<8;w++) {
            U bits=~USED(i,w);
            while(bits) { free++; bits&=bits-1; }
        }
    return free;
}
static void dropPage(U addr) {
    U i=(addr-POOL)/BLOCK,n=(addr>>12)&511;
    USED(i,n/64)&=~(1UL<<(n%64));
    for(U w=0;w<8;w++) if(USED(i,w)) return;
    if(EXTENT_OWNER(i)!=KERNEL_RESERVE_OWNER) EXTENT_OWNER(i)=0;
}
// Short contiguous runs for the PCB and device rings. A bitmap word
// boundary is not a physical boundary. Never cross a 2 MiB extent.
static U runPages(U n) {
    if(!n || n>=64) return 0;
    U mask=(1UL<<n)-1;
    for(U pass=0;pass<2;pass++) for(U i=0;i<EXTENTS;i++) {
        if(EXTENT_OWNER(i)!=(pass?0:SPLIT)) continue;
        for(U w=0;w<8;w++) {
            U bits=~USED(i,w),starts=bits;
            U following=w<7 ? ~USED(i,w+1) : 0;
            for(U k=1;k<n;k++) starts&=(bits>>k)|(following<<(64-k));
            if(!starts) continue;
            U b=__builtin_ctzl(starts),base=POOL+i*BLOCK+(64*w+b)*4096;
            EXTENT_OWNER(i)=SPLIT;
            USED(i,w)|=mask<<b;
            if(b+n>64) USED(i,w+1)|=mask>>(64-b);
            clearWords(base,n*4096);
            return base;
        }
    }
    return 0;
}
static void freeRun(U base,U n) {
    if(base) while(n) dropPage(base+4096*--n);
}
static void releaseLeaves(U table) {
    for(U n=0;n<512;n++) if(LEAF(table,n)) dropPage(PHYS(LEAF(table,n)));
}
static void releaseTable(U table) {
    if(!table) return;
    releaseLeaves(table);
    dropPage(PHYS(table));
}
static int fillLeaf(U s,U table,U n) {
    if(LEAF(table,n)) return 1;
    U p=takePage();
    if(!p) return 0;
    LEAF(table,n)=p|DATA_PTE;
    PRIVATE(s)++;
    return 1;
}
static int runtimePage(U s,U l2,U n) {
    U table=WORD(SLOT(s)+8*l2);
    if(!table) {
        U p=takePage();
        if(!p) return 0;
        table=p|3;
        WORD(SLOT(s)+8*l2)=table;
        PRIVATE(s)++;
        if(l2==3) WORD(SLOT(s)+64*8)=table;
    }
    return fillLeaf(s,table,n);
}
// L1[3] is the elastic arena, L1[4] the GC workspace.
#define RESERVED(s) WORD(CONTEXT(s)+1008)
static int widePage(U s,U addr) {
    U at=ROOT(s)+8*(addr>>30);
    for(U shift=21;shift>=12;shift-=9) {
        if(!WORD(at)) {
            U page=takePage();
            if(!page) return 0;
            WORD(at)=page|3;
            PRIVATE(s)++;
        }
        U table=PHYS(WORD(at));
        if(shift==12) return fillLeaf(s,table,(addr>>12)&511);
        at=table+8*((addr>>shift)&511);
    }
    return 0;
}
static void releasePrivate(U s) {
    if(WORD(CONTEXT(s)+856)==s) for(U i=3;i<=4;i++) {
        U dir=PHYS(WORD(ROOT(s)+8*i));
        if(!dir) continue;
        for(U j=0;j<512;j++) releaseTable(WORD(dir+j*8));
        dropPage(dir);
    }
    releaseLeaves(SLOT(s)+12288);
    for(U i=3;i<=8;i++) releaseTable(WORD(SLOT(s)+8*i));
    // Slot 64 aliases slot 3.
    for(U i=65;i<96;i++) releaseTable(WORD(SLOT(s)+8*i));
    U code=WORD(SLOT(s));
    if(!code) return;
    EACH(i) if(i!=s && WORD(SLOT(i))==code) return;
    if((code&3)==3) releaseTable(code);
    else EXTENT_OWNER((PHYS(code)-POOL)/BLOCK)=0; // shared boot probe
}
