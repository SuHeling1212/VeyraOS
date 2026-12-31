// EL1 only. Virel virt ABI, 320 MiB with centralized scheduling.
#define TABLES 0x45000000UL
#define POOL 0x48200000UL
#define LIMIT 12
#define BLOCK (2UL<<20)
#define SLOT(n) (0x48000000UL+16384UL*((n)-2))
#define WORD(at) (*(volatile U *)(at))
static void invalidate(void) {
    __asm__ volatile("dsb ishst; tlbi vmalle1; dsb ish; isb" ::: "memory");
}
#include "boot.h"
U virel_u64_0_boardInit(void) {
    kernelTables();
    startInterrupts();
    // EL1-only MMIO and non-executable staging mappings.
    WORD(TABLES+4096+80*8)=0x0a000401UL|(3UL<<53);
    for(U i=64;i<160;i++)
        WORD(TABLES+8192+i*8)=(0x40000000UL+i*BLOCK)|0x705UL|(3UL<<53);
    invalidate();
    for(U i=0;i<BLOCK;i+=8) WORD(0x48000000UL+i)=0;
    for(U i=1;i<4;i++) {
        U root=0x48070000UL+i*4096;
        WORD(root)=WORD(TABLES);
        WORD(root+8)=WORD(TABLES+8);
    }
    return 1;
}
static U taskSlot(U handle) {
    if(handle>0x3fffffffffffffffUL) return 0;
    for(U slot=2;slot<LIMIT;slot++)
        if(handle && WORD(SLOT(slot)+8192+296)==handle) return slot;
    return 0;
}
static void install(U slot,U page) {
    // Call only between resume operations with all EL0 mappings detached.
    WORD(SLOT(slot))=0;
    invalidate();
    WORD(SLOT(slot))=page|0x7c5UL|(1UL<<53);
    invalidate();
    __asm__ volatile("ic iallu; dsb sy; isb" ::: "memory");
}

// The context layout is shared with the EL1 exception trampoline.
// Scheduler calls these with all user contexts stopped.
#define CONTEXT(s) (SLOT(s)+8192)
#define SERIAL WORD(0x48030000UL)
#define FRAME_ID(i) WORD(0x48050000UL+8*(i))
#define GRANT(s,n) WORD(SLOT(s)+4096+8*(n))
static void clearWords(U addr,U size) {
    for(U off=0;off<size;off+=8) WORD(addr+off)=0;
}
// One aligned descriptor per optional secondary. CPU0 alone allocates
// extents. The ready flag publishes completion of all stores to the range.
#define CORE(i) (0x48060000UL+64*(i))
U virel_u64_1_coreDescriptor(U i) { return i>0&&i<4?CORE(i):0; }
U virel_u64_1_coreBlocks(U i) { return i>0&&i<4?WORD(CORE(i)+56):0; }
static U coreState(U i) {
    U value;
    __asm__ volatile("ldar %0,[%1]":"=r"(value):"r"(CORE(i)):"memory");
    return value;
}
static void clearExtent(U ram,U index) {
    U i=index%4;
    if(!i || coreState(i)!=1) { clearWords(ram,BLOCK); return; }
    WORD(CORE(i)+8)=ram;
    __asm__ volatile("stlr %0,[%1]; dsb ish; sev"::"r"(2UL),"r"(CORE(i)):"memory");
}
static void joinCores(void) {
    for(U i=1;i<4;i++)
        while(coreState(i)==2) __asm__ volatile("wfe":::"memory");
}
U virel_u64_0_taskCreate(void) {
    for(U s=2;s<LIMIT;s++) {
        U ctx=CONTEXT(s);
        if(WORD(ctx+296)) continue;
        if(SERIAL>=0x7ffffffffffffffcUL) return 0;
        clearWords(SLOT(s),16384);
        // Each address space owns independently allocated 2 MiB extents.
        U count=0;
        for(U i=0;i<83 && count<8;i++){
            U owner=0x48040000UL+i*8;
            if(WORD(owner)) continue;
            WORD(owner)=s;
            U ram=POOL+i*BLOCK;
            clearExtent(ram,count);
            if(count==0){
                U stack=SLOT(s)+12288;
                WORD(SLOT(s)+16)=stack|3;
                for(U j=256;j<512;j++)
                    WORD(stack+j*8)=(ram+j*4096)|0x747UL|(3UL<<53);
            }else if(count<7){
                WORD(SLOT(s)+8*(count+2))=ram|0x745UL|(3UL<<53);
            }else WORD(ctx+312)=ram;
            count++;
        }
        joinCores();
        if(count!=8){
            for(U i=0;i<83;i++) if(WORD(0x48040000UL+i*8)==s) WORD(0x48040000UL+i*8)=0;
            return 0;
        }
        WORD(SLOT(s)+72)=(SLOT(s)+4096)|3;
        install(s,WORD(ctx+312));
        WORD(ctx+856)=SLOT(s);
        WORD(ctx+248)=0x805fffd0;
        WORD(ctx+256)=0x80000000;
        WORD(ctx+264)=0x340;
        SERIAL+=2;
        WORD(ctx+296)=SERIAL/2;
        return SERIAL/2;
    }
    return 0;
}
// Managed workers run the same immutable image with private runtime storage.
// Both kinds of threads reference the leader's live shared page table.
U virel_u64_1_workerCreate(U leader) {
    U root=taskSlot(leader);
    if(!root || !WORD(CONTEXT(root)+864)) return 0;
    U handle=virel_u64_0_taskCreate();
    U s=taskSlot(handle);
    if(!s) return 0;
    WORD(SLOT(s))=WORD(SLOT(root));
    WORD(SLOT(s)+72)=WORD(SLOT(root)+72);
    WORD(CONTEXT(s)+872)=root;
    invalidate();
    return handle;
}
// SVC 5: x0 is an aligned offset into the loaded image, x1 is the argument.
// Each native thread shares the leader's full user table. A separate 2 MiB
// slot maps a 1 MiB stack with the lower half left as an unmapped guard.
U virel_u64_2_threadCreate(U leader,U caller) {
    U root=taskSlot(leader),from=taskSlot(caller);
    if(!root||!from||WORD(CONTEXT(from)+304)!=5 ||
       WORD(CONTEXT(from)+856)!=SLOT(root)) return 0;
    U off=WORD(CONTEXT(from));
    if((off&3)||off>=WORD(CONTEXT(root)+864)||SERIAL>=0x7ffffffffffffffcUL) return 0;
    U s=2;
    while(s<LIMIT && WORD(CONTEXT(s)+296)) s++;
    if(s==LIMIT) return 0;
    U i=0;
    while(i<83 && WORD(0x48040000UL+i*8)) i++;
    if(i==83) return 0;
    WORD(0x48040000UL+i*8)=s;
    U ram=POOL+i*BLOCK,stack=SLOT(s)+12288,ctx=CONTEXT(s);
    clearWords(SLOT(s),16384);
    clearWords(ram,BLOCK);
    for(U j=256;j<512;j++) WORD(stack+j*8)=(ram+j*4096)|0x747UL|(3UL<<53);
    WORD(SLOT(root)+8*(10+s))=stack|3;
    invalidate();
    WORD(ctx)=WORD(CONTEXT(from)+8);
    WORD(ctx+248)=0x80000000UL+(11+s)*BLOCK;
    WORD(ctx+256)=0x80000000UL+off;
    WORD(ctx+264)=0x340;
    WORD(ctx+856)=SLOT(root);
    WORD(ctx+872)=root;
    SERIAL+=2;
    WORD(ctx+296)=SERIAL/2;
    return SERIAL/2;
}
U virel_u64_1_taskRelease(U handle) {
    U slot=taskSlot(handle);
    if(!slot) return 0;
    for(U i=2;i<LIMIT;i++) if(WORD(CONTEXT(i)+872)==slot) return 0;
    U root=WORD(CONTEXT(slot)+872);
    if(root && WORD(CONTEXT(slot)+856)==SLOT(root)) {
        WORD(SLOT(root)+8*(10+slot))=0;
        invalidate();
    }
    clearWords(SLOT(slot),16384);
    invalidate();
    for(U i=0;i<83;i++) if(WORD(0x48040000UL+i*8)==slot) WORD(0x48040000UL+i*8)=0;
    return 1;
}
static U page(U index) { return 0x52800000UL+4096*index; }
static U descriptor(U index) { return page(index)|0x747UL|(3UL<<53); }
U virel_u64_0_frameAlloc(void) {
    for(U i=0;i<6144;i++) if(!FRAME_ID(i)) {
        if(FRAME_ID(6144)==~0UL) return 0;
        clearWords(page(i),4096);
        FRAME_ID(i)=++FRAME_ID(6144);
        return FRAME_ID(i);
    }
    return 0;
}
U virel_u64_3_frameMap(U task,U n,U id) {
    U slot=taskSlot(task);
    if(!slot||!n||n>256||!id||GRANT(slot,n)) return 0;
    for(U i=0;i<6144;i++) if(FRAME_ID(i)==id) {
        GRANT(slot,n)=descriptor(i);
        invalidate();
        return 1;
    }
    return 0;
}
U virel_u64_2_frameUnmap(U task,U n) {
    U slot=taskSlot(task);
    if(!slot||!n||n>256||!GRANT(slot,n)) return 0;
    GRANT(slot,n)=0;
    invalidate();
    return 1;
}
U virel_u64_1_frameFree(U id) {
    if(!id) return 0;
    for(U i=0;i<6144;i++) if(FRAME_ID(i)==id) {
        for(U s=2;s<LIMIT;s++) for(U n=1;n<=256;n++)
            if(GRANT(s,n)==descriptor(i)) GRANT(s,n)=0;
        invalidate();
        FRAME_ID(i)=0;
        return 1;
    }
    return 0;
}
U virel_u64_1_eventValue(U task) {
    U s=taskSlot(task);
    return s?WORD(CONTEXT(s)+280):0;
}
U virel_u64_2_reply(U task,U value) {
    U s=taskSlot(task);
    if(!s||!WORD(CONTEXT(s)+304)) return 0;
    WORD(CONTEXT(s))=value;
    WORD(CONTEXT(s)+304)=0;
    return 1;
}
U virel_u64_1_probePage(U handle) {
    U s=taskSlot(handle);
    return s?WORD(CONTEXT(s)+312):0;
}
U virel_u64_0_clockMillis(void) {
    U now,hz;
    __asm__ volatile("isb; mrs %0,cntvct_el0; mrs %1,cntfrq_el0":"=r"(now),"=r"(hz));
    return now/hz*1000+(now%hz)*1000/hz;
}
// Remove only the mapping made by this grant, never a replacement page.
U virel_u64_3_frameRevoke(U task,U n,U id) {
    U s=taskSlot(task);
    if(!s || !n || n>256 || !id) return 0;
    for(U i=0;i<6144;i++)
        if(FRAME_ID(i)==id && GRANT(s,n)==descriptor(i))
            return virel_u64_2_frameUnmap(task,n);
    return 0;
}

// CPU0 issues each handle at most once per batch. State 3 owns the
// selected context until the issuing CPU observes state 1 again.
U virel_u64_3_dispatchCore(U i,U task,U ticks) {
    if(!i||i>3||coreState(i)!=1||!taskSlot(task)) return 0;
    WORD(CORE(i)+16)=task;
    WORD(CORE(i)+24)=ticks;
    __asm__ volatile("stlr %0,[%1]; dsb ish; sev"::"r"(3UL),"r"(CORE(i)):"memory");
    return 1;
}
U virel_i64_1_joinCore(U i) {
    if(!i||i>3) return -1;
    while(coreState(i)==3) __asm__ volatile("wfe":::"memory");
    return WORD(CORE(i)+32);
}
U virel_u64_0_schedulerWidth(void) {
    U i=1;
    while(i<4 && coreState(i)==1) i++;
    return i;
}
// Resolve live mappings between batches. Never accept an EL0 address.
static U messagePage(U handle,U n) {
    U slot=taskSlot(handle);
    if(!slot||n<1||n>256) return 0;
    U addr=GRANT(slot,n)&0x0000fffffffff000UL;
    return addr>=page(0)&&addr<page(6144)?addr:0;
}
U virel_u64_2_messageRead(U handle,U index) {
    U addr=messagePage(handle,1);
    if(!addr||index>=512) return 512;
    U value=WORD(addr+index*8);
    return value<=511?value:512;
}
U virel_u64_3_messageWrite(U handle,U index,U value) {
    U addr=messagePage(handle,1);
    if(!addr||index>=512||value>(index?255:511)) return 0;
    WORD(addr+index*8)=value;
    return 1;
}
