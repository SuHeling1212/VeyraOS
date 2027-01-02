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
static U attachFrame(U slot,U n,U i) {
    if(!slot||!n||n>256||i==FRAME_COUNT||GRANT(slot,n)) return 0;
    FRAME_KEY(slot,n)=i;
    U k=FRAME_NODE(slot,n),head=FRAME_FIRST(i);
    FRAME_NEXT(k)=head;
    FRAME_PREV(k)=0;
    if(head) FRAME_PREV(head)=k;
    FRAME_FIRST(i)=k;
    GRANT(slot,n)=descriptor(i);
    return 1;
}
U virel_u64_3_frameMap(U task,U n,U id) {
    if(!attachFrame(taskSlot(task),n,frameIndex(id))) return 0;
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


// One owned off-screen pixel surface per process leader. Frames come from
// the ordinary physical pool; no storage is reserved per process. The caller
// of the legacy small format receives a contiguous range of otherwise-unused shared-page slots.
// 64 bits per pixel in the EL0 Shared ABI, low 24 bits are RGB.
#define SURFACE_MAX_W 1920UL
#define SURFACE_MAX_H 1080UL
#define SURFACE_BASE(s) WORD(CONTEXT(s)+1120)
#define SURFACE_W(s) WORD(CONTEXT(s)+1128)
#define SURFACE_H(s) WORD(CONTEXT(s)+1136)
#define SURFACE_COUNT(s) WORD(CONTEXT(s)+1144)
// L2 96..99 follow the managed heap and precede sparse storage.
// 257 is a format tag outside the Shared page namespace.
#define PACKED 257UL
#define PIXEL_TABLE(s,k) WORD(SLOT(s)+8*(96+(k)))
_Static_assert(SURFACE_MAX_W*SURFACE_MAX_H<=4*512*1024,"pixel VA");
static int packedSize(U w,U h) { return w>400 || h>256; }
static void releasePixels(U s) {
    U retired[4];
    for(U i=0;i<4;i++) {
        retired[i]=PIXEL_TABLE(s,i);
        PIXEL_TABLE(s,i)=0;
    }
    invalidate();
    for(U i=0;i<4;i++) releaseTable(retired[i]);
}
U virel_u64_1_surfaceClose(U task);
// Stage detached page tables. Nothing becomes accessible until all pages
// exist. Close performs break-before-make while the scheduler is quiescent.
static U replacePixels(U task,U s,U w,U h) {
    U tables[4]={0},count=(w*h+1023)/1024;
    for(U i=0;i<count;i++) {
        U k=i/512;
        if(!tables[k]) {
            U t=takePage();
            if(!t) goto fail;
            tables[k]=t|3;
        }
        U addr=takePage();
        if(!addr) goto fail;
        LEAF(tables[k],i%512)=addr|DATA_PTE;
    }
    if(!virel_u64_1_surfaceClose(task)) goto fail;
    for(U k=0;k<4;k++) PIXEL_TABLE(s,k)=tables[k];
    SURFACE_BASE(s)=PACKED;
    SURFACE_COUNT(s)=count;
    SURFACE_W(s)=w;
    SURFACE_H(s)=h;
    invalidate();
    return PACKED;
fail:
    for(U k=0;k<4;k++) releaseTable(tables[k]);
    return 0;
}
static U surfaceSlot(U task) {
    U s=taskSlot(task);
    return s&&!WORD(CONTEXT(s)+872)?s:0;
}
U virel_u64_3_surfaceOpen(U task,U width,U height) {
    U s=surfaceSlot(task);
    if(!s||SURFACE_COUNT(s)||!width||width>SURFACE_MAX_W||!height||height>SURFACE_MAX_H) return 0;
    if(packedSize(width,height)) return replacePixels(task,s,width,height);
    U count=(width*height+511)/512,first=0,run=0;
    // Keep the three existing message/network control slots available.
    for(U n=4;n<=256;n++) {
        if(GRANT(s,n)) { run=0; continue; }
        if(!run) first=n;
        if(++run==count) break;
    }
    if(run!=count) return 0;
    U ids[253],n=0;
    for(;n<count;n++) {
        U id=virel_u64_0_frameAlloc();
        if(!id) break;
        if(!attachFrame(s,first+n,frameIndex(id))) {
            virel_u64_1_frameFree(id); break;
        }
        ids[n]=id;
    }
    if(n!=count) {
        // Remove all prepared mappings before giving a single page back.
        for(U i=0;i<n;i++) detachPage(s,first+i);
        if(n) invalidate();
        for(U i=0;i<n;i++) virel_u64_1_frameFree(ids[i]);
        return 0;
    }
    SURFACE_BASE(s)=first;
    SURFACE_COUNT(s)=count;
    SURFACE_W(s)=width;
    SURFACE_H(s)=height;
    invalidate();
    return first;
}
U virel_u64_1_surfaceClose(U task) {
    U s=surfaceSlot(task);
    if(!s) return 0;
    U count=SURFACE_COUNT(s),first=SURFACE_BASE(s);
    if(!count) return 1; // idempotent cleanup
    if(first==PACKED) {
        releasePixels(s);
        SURFACE_BASE(s)=SURFACE_COUNT(s)=SURFACE_W(s)=SURFACE_H(s)=0;
        return 1;
    }
    U ids[253];
    if(count>253||first<4||first+count>257) return 0;
    for(U i=0;i<count;i++) {
        U slot=first+i,index=FRAME_KEY(s,slot);
        if(!GRANT(s,slot)||index>=FRAME_COUNT||!FRAME_ID(index)||GRANT(s,slot)!=descriptor(index)) return 0;
        ids[i]=FRAME_ID(index);
    }
    for(U i=0;i<count;i++) detachPage(s,first+i);
    invalidate();
    for(U i=0;i<count;i++) virel_u64_1_frameFree(ids[i]);
    SURFACE_BASE(s)=SURFACE_COUNT(s)=SURFACE_W(s)=SURFACE_H(s)=0;
    return 1;
}
// Resize keeps the Surface identity and old mapping on allocation failure.
// On success contents are cleared: callers explicitly redraw at the new stride.
U virel_u64_3_surfaceResize(U task,U width,U height) {
    U s=surfaceSlot(task);
    if(!s||!SURFACE_COUNT(s)||!width||width>SURFACE_MAX_W||!height||height>SURFACE_MAX_H) return 0;
    U old=SURFACE_COUNT(s),first=SURFACE_BASE(s),count=(width*height+511)/512;
    if(width==SURFACE_W(s)&&height==SURFACE_H(s)) return first;
    if(packedSize(width,height)) return replacePixels(task,s,width,height);
    if(first==PACKED) {
        // Legacy open only publishes metadata on success. Its mappings are
        // disjoint from the old pixel window, so rollback needs no remap.
        SURFACE_COUNT(s)=0;
        U next=virel_u64_3_surfaceOpen(task,width,height);
        if(next) releasePixels(s);
        else SURFACE_COUNT(s)=old;
        return next;
    }
    if(old>253||first<4||first+old>257) return 0;
    U oldids[253],newids[253];
    for(U i=0;i<old;i++) {
        U index=FRAME_KEY(s,first+i);
        if(!GRANT(s,first+i)||index>=FRAME_COUNT||!FRAME_ID(index)||GRANT(s,first+i)!=descriptor(index)) return 0;
        oldids[i]=FRAME_ID(index);
    }
    U target=first,keep=old<count?old:count;
    // Prefer in-place growth/shrink. If it would overwrite another mapping,
    // allocate a separate contiguous range before releasing the old one.
    int inplace=first+count<=257;
    if(inplace) for(U n=old;n<count;n++) if(GRANT(s,first+n)) { inplace=0;break; }
    if(!inplace) {
        U run=0;target=0;keep=0;
        for(U n=4;n<=256;n++) {
            if(GRANT(s,n)) { run=0;continue; }
            if(!run) target=n;
            if(++run==count) break;
        }
        if(run!=count) return 0;
    }
    U made=keep;
    for(;made<count;made++) {
        U id=virel_u64_0_frameAlloc();
        if(!id) break;
        if(!attachFrame(s,target+made,frameIndex(id))) { virel_u64_1_frameFree(id);break; }
        newids[made]=id;
    }
    if(made!=count) {
        for(U i=keep;i<made;i++) detachPage(s,target+i);
        if(made>keep) invalidate();
        for(U i=keep;i<made;i++) virel_u64_1_frameFree(newids[i]);
        return 0;
    }
    for(U i=keep;i<old;i++) detachPage(s,first+i);
    invalidate();
    for(U i=keep;i<old;i++) virel_u64_1_frameFree(oldids[i]);
    // Clear retained pixels as their stride changes; freshly allocated pages
    // are zeroed by the ordinary frame allocator.
    for(U i=0;i<keep;i++) {
        U addr=page(frameIndex(oldids[i]));
        for(U off=0;off<4096;off+=8) WORD(addr+off)=0;
    }
    SURFACE_BASE(s)=target;SURFACE_COUNT(s)=count;SURFACE_W(s)=width;SURFACE_H(s)=height;
    return target;
}
U virel_u64_1_surfaceBase(U task) {
    U s=surfaceSlot(task);
    return s?SURFACE_BASE(s):0;
}
