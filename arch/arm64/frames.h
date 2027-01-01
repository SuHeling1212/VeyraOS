// CPU0 mutates mappings between batches only. The metadata is zeroed by
// boardInit. Recycled frame indices are stored one-based, zero means empty.
#define FRAME_COUNT 6144UL
#define FREE_HEAD WORD(0x45500000UL)
#define UNUSED WORD(0x45500008UL)
#define GENERATION WORD(0x45500010UL)
#define FRAME_FIRST(i) WORD(0x45510000UL+8*(i))
// EL1 identity map ends below 2 GiB. Store two physical links per
// mapping in the last half of the context page, never in an EL0 PTE.
#define FRAME_NEXT(k) (*(volatile W *)(k))
#define FRAME_PREV(k) (*(volatile W *)((k)+4))
#define FRAME_NODE(s,n) (CONTEXT(s)+2048+8*((n)-1))
#define FRAME_KEY(s,n) (*(volatile H *)(CONTEXT(s)+1536+2*((n)-1)))
#define page(i) WORD(0x45530000UL+8*(i))
static U descriptor(U index) { return page(index)|0x747UL|(3UL<<53); }
static U frameIndex(U id) {
    U i=id&8191;
    return id && i<FRAME_COUNT && FRAME_ID(i)==id ? i : FRAME_COUNT;
}
U virel_u64_0_frameAlloc(void) {
    if(GENERATION==((1UL<<40)-1)) return 0;
    U i;
    if(FREE_HEAD) {
        i=FREE_HEAD-1;
        FREE_HEAD=FRAME_FIRST(i);
        FRAME_FIRST(i)=0;
    } else {
        if(UNUSED==FRAME_COUNT) return 0;
        i=UNUSED++;
    }
    page(i)=takePage();
    if(!page(i)) { FRAME_FIRST(i)=FREE_HEAD; FREE_HEAD=i+1; return 0; }
    FRAME_ID(i)=(++GENERATION<<13)|i;
    return FRAME_ID(i);
}
U virel_u64_3_frameMap(U task,U n,U id) {
    U slot=taskSlot(task),i=frameIndex(id);
    if(!slot||!n||n>256||i==FRAME_COUNT||GRANT(slot,n)) return 0;
    FRAME_KEY(slot,n)=i;
    U k=FRAME_NODE(slot,n),head=FRAME_FIRST(i);
    FRAME_NEXT(k)=head;
    FRAME_PREV(k)=0;
    if(head) FRAME_PREV(head)=k;
    FRAME_FIRST(i)=k;
    GRANT(slot,n)=descriptor(i);
    invalidate();
    return 1;
}
static void detachPage(U slot,U n) {
    U i=FRAME_KEY(slot,n);
    U k=FRAME_NODE(slot,n),left=FRAME_PREV(k),right=FRAME_NEXT(k);
    if(left) FRAME_NEXT(left)=right;
    else FRAME_FIRST(i)=right;
    if(right) FRAME_PREV(right)=left;
    GRANT(slot,n)=0;
}
U virel_u64_2_frameUnmap(U task,U n) {
    U slot=taskSlot(task);
    if(!slot||!n||n>256||!GRANT(slot,n)) return 0;
    detachPage(slot,n);
    invalidate();
    return 1;
}
U virel_u64_1_frameFree(U id) {
    U i=frameIndex(id);
    if(i==FRAME_COUNT) return 0;
    if(FRAME_FIRST(i)) {
        while(FRAME_FIRST(i)) {
            U k=FRAME_FIRST(i);
            detachPage((k&~4095UL)-8192,1+(k%2048)/8);
        }
        invalidate();
    }
    dropPage(page(i)); page(i)=0;
    FRAME_ID(i)=0;
    FRAME_FIRST(i)=FREE_HEAD;
    FREE_HEAD=i+1;
    return 1;
}
U virel_u64_3_frameRevoke(U task,U n,U id) {
    U s=taskSlot(task),i=frameIndex(id);
    if(!s||!n||n>256||i==FRAME_COUNT||GRANT(s,n)!=descriptor(i)) return 0;
    detachPage(s,n);
    invalidate();
    return 1;
}
