// CPU0 only, between EL0 batches. Split physical extents on demand and
// return empty ones to the common pool. Each extent has an 8-word bitmap.
#define EXTENT_OWNER(i) WORD(0x48040000UL+8*(i))
#define SPLIT 0xffffUL
#define USED(i,w) WORD(0x48190000UL+64*(i)+8*(w))
#define PHYS(x) ((x)&0x0000fffffffff000UL)
#define LEAF(t,n) WORD(PHYS(t)+8*(n))
#define DATA_PTE (0x747UL|(3UL<<53))
#define CODE_PTE (0x7c7UL|(1UL<<53))
#define PRIVATE(s) WORD(CONTEXT(s)+904)
_Static_assert(0x48190000UL+64*EXTENTS <= SLOT_BASE,"page metadata overlap");

static U takePage(void) {
    U freeBlock=EXTENTS;
    for(U i=0;i<EXTENTS;i++) {
        if(!EXTENT_OWNER(i) && freeBlock==EXTENTS) freeBlock=i;
        if(EXTENT_OWNER(i)!=SPLIT) continue;
        for(U w=0;w<8;w++) {
            U bits=~USED(i,w);
            if(!bits) continue;
            U bit=__builtin_ctzl(bits);
            USED(i,w)|=1UL<<bit;
            U addr=POOL+i*BLOCK+4096*(64*w+bit);
            clearWords(addr,4096);
            return addr;
        }
    }
    if(freeBlock==EXTENTS) return 0;
    EXTENT_OWNER(freeBlock)=SPLIT;
    USED(freeBlock,0)=1;
    U addr=POOL+freeBlock*BLOCK;
    clearWords(addr,4096);
    return addr;
}
static void dropPage(U addr) {
    U i=(addr-POOL)/BLOCK,n=(addr>>12)&511;
    USED(i,n/64)&=~(1UL<<(n%64));
    for(U w=0;w<8;w++) if(USED(i,w)) return;
    EXTENT_OWNER(i)=0;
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
static void releasePrivate(U s) {
    releaseLeaves(SLOT(s)+12288);
    for(U i=3;i<=8;i++) releaseTable(WORD(SLOT(s)+8*i));
    // Slot 64 aliases slot 3.
    for(U i=65;i<=71;i++) releaseTable(WORD(SLOT(s)+8*i));
    U code=WORD(SLOT(s));
    if(!code) return;
    for(U i=2;i<LIMIT;i++) if(i!=s && WORD(SLOT(i))==code) return;
    if((code&3)==3) releaseTable(code);
    else EXTENT_OWNER((PHYS(code)-POOL)/BLOCK)=0; // shared boot probe
}
