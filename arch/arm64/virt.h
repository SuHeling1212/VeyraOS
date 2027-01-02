#include "layout.h"
// EL1 only. Virel virt ABI, centralized scheduling.
#define TABLES 0x45000000UL
#define POOL (POOL_BASE+0UL)
#define NEXT(s) WORD(CONTEXT(s)+960)
#define EACH(s) for(U s=WORD(ACTIVE_HEAD);s;s=NEXT(s))
#define BLOCK (2UL<<20)
#define SLOT(n) (n)
#define CONTEXT(s) (SLOT(s)+8192)
#define ROOT(s) WORD(CONTEXT(s)+968)
#define ENDPOINT(s) WORD(CONTEXT(s)+976)
#define WORD(at) (*(volatile U *)(at))
static void invalidate(void) {
    // Destruction, permission revocation and shared topology changes must
    // invalidate every participating CPU before pages can be reused.
    __asm__ volatile("dsb ishst; tlbi vmalle1is; dsb ish; isb" ::: "memory");
}
static void publishFaultPage(void) {
    // Only publishes a formerly invalid leaf while all other CPU contexts
    // are stopped. enter.S invalidates the local TLB on every resume, so a
    // fresh mapping needs no broadcast to sleeping secondary CPUs.
    __asm__ volatile("dsb ishst; tlbi vmalle1; dsb ish; isb" ::: "memory");
}
#include "boot.h"
U virel_u64_0_boardInit(void) {
    kernelTables();
    startInterrupts();
    // EL1-only MMIO and non-executable staging mappings.
    WORD(TABLES+4096+80*8)=0x0a000401UL|(3UL<<53);
    for(U i=42;i<VEYRA_RAM_MIB/2;i++)
        WORD(TABLES+8192+i*8)=(0x40000000UL+i*BLOCK)|0x705UL|(3UL<<53);
    invalidate();
    for(U i=0;i<BLOCK;i+=8) WORD(0x45400000UL+i)=0;
#ifdef VEYRA_VKM
    // Protect boot images until vkPrepare installs per-page ownership.
    WORD(0x45440000UL)=0xfffb;
#endif
    for(U i=EXTENTS-KERNEL_RESERVE_EXTENTS;i<EXTENTS;i++)
        WORD(0x45440000UL+8*i)=KERNEL_RESERVE_OWNER;
    for(U i=1;i<4;i++) {
        U root=0x45470000UL+i*4096;
        WORD(root)=WORD(TABLES);
        WORD(root+8)=WORD(TABLES+8);
        WORD(root+510*8)=WORD(TABLES+510*8);
        WORD(root+511*8)=WORD(TABLES+511*8);
    }
    return 1;
}
static U taskSlot(U handle) {
    if(!handle||handle>0x3fffffffffffffffUL) return 0;
    U fast=WORD(0x45410000UL+8*(handle%4096));
    if(fast && WORD(CONTEXT(fast)+296)==handle) return fast;
    EACH(slot)
        if(WORD(CONTEXT(slot)+296)==handle) return slot;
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
#define SERIAL WORD(0x45430000UL)
#define FRAME_ID(i) WORD(0x45450000UL+8*(i))
#define GRANT(s,n) WORD(SLOT(s)+4096+8*(n))
static void clearWords(U addr,U size) {
    for(U off=0;off<size;off+=8) WORD(addr+off)=0;
}
// One aligned descriptor per optional secondary. CPU0 alone allocates
// extents. The ready flag publishes completion of all stores to the range.
#define RUN_LINK(s) WORD(CONTEXT(s)+1088)
#define RUN_TICKS(s) WORD(CONTEXT(s)+1096)
#define RUN_RESULT(s) WORD(CONTEXT(s)+1104)
#define RUN_OWNER(s) WORD(CONTEXT(s)+1112)
#define CORE(i) (0x45460000UL+64*(i))
U virel_u64_1_coreDescriptor(U i) { return i>0&&i<4?CORE(i):0; }
U virel_u64_1_coreBlocks(U i) { return i>0&&i<4?WORD(CORE(i)+56):0; }
static U coreState(U i) {
    U value;
    __asm__ volatile("ldar %0,[%1]":"=r"(value):"r"(CORE(i)):"memory");
    return value;
}
// CPU0 owns deadlines. Use the virtual timer as a backstop for a lost
// SEV. On timeout never recycle a context still accessible to a secondary.
#define WORK_START(i) WORD(0x45460200UL+8*(i))
static U workClock(void) {
    U ticks;
    __asm__ volatile("isb; mrs %0,cntvct_el0":"=r"(ticks));
    return ticks;
}
static void waitWorker(U i,U expected) {
    U hz;
    __asm__ volatile("mrs %0,cntfrq_el0":"=r"(hz));
    U elapsed=workClock()-WORK_START(i);
    if(elapsed>hz*60 && coreState(i)==expected) {
        // BRK immediate records the secondary index in ESR_EL1.
        if(i==1) __asm__ volatile("brk #0x701");
        if(i==2) __asm__ volatile("brk #0x702");
        __asm__ volatile("brk #0x703");
    }
    __asm__ volatile("msr cntv_tval_el0,%0; msr cntv_ctl_el0,%1; isb; wfe;"
                     "msr cntv_ctl_el0,xzr; isb"::"r"(hz/100),"r"(1UL):"memory");
}
static void clearExtent(U ram,U index) {
    U i=index%4;
    if(!i || coreState(i)!=1) { clearWords(ram,BLOCK); return; }
    WORD(CORE(i)+8)=ram;
    WORK_START(i)=workClock();
    __asm__ volatile("stlr %0,[%1]; dsb ish; sev"::"r"(2UL),"r"(CORE(i)):"memory");
}
static void joinCores(void) {
    for(U i=1;i<4;i++)
        while(coreState(i)==2) waitWorker(i,2);
}
#include "pages.h"
#include "kernel_heap.h"
static void advanceSerial(void) {
    SERIAL+=2;
    // Skip handles whose join opcode would alias the heap discard range.
    if(SERIAL/2+65536==0x40000000UL) SERIAL+=2*0x4001UL;
}
static U createTask(U leader) {
    if(SERIAL>=0x7ffffffffffffffcUL) return 0;
    U s=runPages(4);
    if(s) {
        U ctx=CONTEXT(s),root=takePage();
        if(!root) { freeRun(s,4); return 0; }
        ROOT(s)=root;
        WORD(root)=WORD(TABLES);
        WORD(root+8)=WORD(TABLES+8);
        WORD(root+510*8)=WORD(TABLES+510*8);
        WORD(root+511*8)=WORD(TABLES+511*8);
        WORD(root+16)=s|3;
        RESERVED(s)=1;
        NEXT(s)=WORD(ACTIVE_HEAD);
        WORD(ACTIVE_HEAD)=s;
        WORD(SLOT(s)+16)=(SLOT(s)+12288)|3;
        WORD(SLOT(s)+72)=(SLOT(s)+4096)|3;
        if(leader) WORD(SLOT(s))=WORD(SLOT(leader));
        invalidate();
        WORD(ctx+856)=SLOT(s);
        WORD(ctx+248)=0x805fffd0;
        WORD(ctx+256)=0x80000000;
        WORD(ctx+264)=0x340;
        advanceSerial();
        WORD(0x45410000UL+8*((SERIAL/2)%4096))=s; WORD(ctx+296)=SERIAL/2;
        return SERIAL/2;
    }
    return 0;
}
U virel_u64_0_taskCreate(void) { return createTask(0); }
#include "regions.h"
// Managed workers run the same immutable image with private runtime storage.
// Both kinds of threads reference the leader's live shared page table.
U virel_u64_1_workerCreate(U leader) {
    U root=taskSlot(leader);
    if(!root || !WORD(CONTEXT(root)+864)) return 0;
    U handle=createTask(root);
    U s=taskSlot(handle);
    if(!s) return 0;
    WORD(SLOT(s)+72)=WORD(SLOT(root)+72);
    for(U n=0;n<32;n++) REGION(s,n)=REGION(root,n);
    for(U n=0;n<32;n++) SPARSE(s,n)=SPARSE(root,n);
    WORD(CONTEXT(root)+1016)++;
    WORD(CONTEXT(s)+872)=root;
    invalidate();
    return handle;
}
// SVC 5: x0 is an aligned offset into the loaded image, x1 is the argument.
// Each native thread shares the leader's full user table. A separate 2 MiB
// slot maps a 1 MiB stack with the lower half left as an unmapped guard.
U virel_u64_2_threadCreate(U leader,U caller) {
    U root=taskSlot(leader),from=leader==caller?root:taskSlot(caller);
    if(root) WORD(0x45410000UL+8*(leader%4096))=root;
    if(!root||!from||WORD(CONTEXT(from)+304)!=5 ||
       WORD(CONTEXT(from)+856)!=SLOT(root)) return 0;
    U off=WORD(CONTEXT(from));
    if((off&3)||off>=WORD(CONTEXT(root)+864)||SERIAL>=0x7ffffffffffffffcUL) return 0;
    U s=runPages(4);
    if(!s) return 0;
    U stack=s+12288,ctx=CONTEXT(s),index=0;
    ROOT(s)=ROOT(root);
    U hint=WORD(CONTEXT(root)+1024);
    for(index=hint?hint:5*512;index<KERNEL_META_BASE/BLOCK;index++) {
        U at=ROOT(s)+8*(index/512);
        if(!WORD(at)) {
            U table=takePage();
            if(!table) break;
            WORD(at)=table|3;
        }
        U cell=PHYS(WORD(at))+8*(index%512);
        if(WORD(cell)) continue;
        WORD(cell)=stack|3;
        WORD(ctx+992)=index;
        WORD(CONTEXT(root)+1024)=index+1;
        break;
    }
    if(!WORD(ctx+992)) { freeRun(s,4); return 0; }
    NEXT(s)=WORD(ACTIVE_HEAD);
    WORD(ACTIVE_HEAD)=s;
    invalidate();
    WORD(ctx)=WORD(CONTEXT(from)+8);
    WORD(ctx+248)=(index+1)*BLOCK;
    WORD(ctx+256)=0x80000000UL+off;
    WORD(ctx+264)=0x340;
    WORD(ctx+856)=SLOT(root);
    WORD(CONTEXT(root)+1016)++;
    WORD(ctx+872)=root;
    advanceSerial();
    WORD(0x45410000UL+8*((SERIAL/2)%4096))=s; WORD(ctx+296)=SERIAL/2;
    return SERIAL/2;
}
#include "frames.h"
U virel_u64_1_taskRelease(U handle) {
    U slot=taskSlot(handle);
    if(!slot) return 0;
    if(RUN_OWNER(slot) || WORD(CONTEXT(slot)+1016)) return 0;
    // Surface frames must be freed, not merely detached from the dead task.
    if(SURFACE_COUNT(slot)&&!virel_u64_1_surfaceClose(handle)) return 0;
    U root=WORD(CONTEXT(slot)+872);
    if(root) WORD(CONTEXT(root)+1016)--;
    if(root && WORD(CONTEXT(slot)+856)==SLOT(root)) {
        U idx=WORD(CONTEXT(slot)+992),at=ROOT(slot)+8*(idx/512),table=PHYS(WORD(at));
        WORD(table+8*(idx%512))=0;
        if(idx<WORD(CONTEXT(root)+1024)) WORD(CONTEXT(root)+1024)=idx;
        U j=0;
        while(j<512&&!WORD(table+j*8)) j++;
        if(j==512) { WORD(at)=0; dropPage(table); }
        invalidate();
    }
    for(U n=1;n<=256;n++) if(GRANT(slot,n)) detachPage(slot,n);
    freeRun(ENDPOINT(slot),3);
    releasePrivate(slot);
    if(WORD(CONTEXT(slot)+856)==slot) dropPage(ROOT(slot));
    U link=ACTIVE_HEAD;
    while(WORD(link)!=slot) link=CONTEXT(WORD(link))+960;
    WORD(link)=NEXT(slot);
    U cache=0x45410000UL+8*(handle%4096);
    if(WORD(cache)==slot) WORD(cache)=0;
    freeRun(slot,4);
    invalidate();
    for(U i=0;i<EXTENTS;i++) if(WORD(0x45440000UL+i*8)==slot) WORD(0x45440000UL+i*8)=0;
    return 1;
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
    if(!s || WORD(SLOT(s))) return 0;
    // The boot-only probe is copied by assembly before fault handling runs.
    // It is identical across all test contexts; keep one shared code extent.
    U base=0;
    for(U i=0;i<EXTENTS;i++) if(EXTENT_OWNER(i)==0xfffe) base=POOL+i*BLOCK;
    if(!base) for(U i=0;i<EXTENTS;i++) if(!EXTENT_OWNER(i)) {
        EXTENT_OWNER(i)=0xfffe;
        base=POOL+i*BLOCK;
        clearWords(base,BLOCK);
        break;
    }
    if(!base || !runtimePage(s,2,511) || !runtimePage(s,3,0)) return 0;
    if(!runtimePage(s,4,64) || !runtimePage(s,4,256)) return 0;
    if(!widePage(s,0x101000000UL)||!widePage(s,0xc0000000UL)) return 0;
    install(s,base);
    return base;
}
U virel_u64_0_clockMillis(void) {
    U now,hz;
    __asm__ volatile("isb; mrs %0,cntvct_el0; mrs %1,cntfrq_el0":"=r"(now),"=r"(hz));
    return now/hz*1000+(now%hz)*1000/hz;
}
// Intrusive per-CPU run lists. Nodes live in the private context page,
// after stack allocator state and before FRAME_KEY. CPU0 publishes an
// immutable list with release semantics. Only the consuming CPU writes
// results. No context is released before acquire-completion of every list.
U virel_u64_3_queueCore(U i,U handle,U ticks) {
    if(i<1 || i>3 || coreState(i)!=1 || !ticks || ticks>=0x80000000UL) return 0;
    U s=taskSlot(handle);
    if(!s || RUN_OWNER(s)) return 0;
    RUN_LINK(s)=0;
    RUN_TICKS(s)=ticks;
    RUN_RESULT(s)=~0UL;
    RUN_OWNER(s)=i;
    U tail=WORD(CORE(i)+24);
    if(tail && WORD(CORE(i)+48)) RUN_LINK(tail)=s;
    else WORD(CORE(i)+16)=s;
    WORD(CORE(i)+24)=s;
    WORD(CORE(i)+48)=1;
    return 1;
}
U virel_u64_1_startQueue(U i) {
    if(i<1 || i>3 || coreState(i)!=1 || !WORD(CORE(i)+48)) return 0;
    WORD(CORE(i)+48)=0;
    WORK_START(i)=workClock();
    __asm__ volatile("stlr %0,[%1]; dsb ish; sev"::"r"(4UL),"r"(CORE(i)):"memory");
    return 1;
}
// Observe a single secondary without waiting for the other cores. The
// acquire load pairs with its release of state=1 after writing the result.
U virel_u64_1_queueReady(U i) {
    return i>0&&i<4&&coreState(i)==1;
}
U virel_u64_0_waitCoreEvent(void) {
    for(U i=1;i<4;i++) if(coreState(i)==4) {
        waitWorker(i,4);
        break;
    }
    return 1;
}
// Diagnostic: count a re-dispatch after a core has already finished a slice
// in the same round while another secondary still owns a user context.
U virel_u64_1_recordOverlapRefill(U i) {
    if(!i||i>3||coreState(i)!=4) return 0;
    for(U peer=1;peer<4;peer++) if(peer!=i&&coreState(peer)==4) {
        WORD(CORE(0)+40)++;
        return 1;
    }
    return 0;
}
U virel_u64_0_overlapRefills(void) { return WORD(CORE(0)+40); }
U virel_u64_1_joinQueue(U i) {
    if(i<1 || i>3) return 0;
    while(coreState(i)==4) waitWorker(i,4);
    return coreState(i)==1;
}
U virel_i64_1_queueResult(U handle) {
    U s=taskSlot(handle);
    if(!s || !RUN_OWNER(s) || RUN_OWNER(s)>3 || WORD(CORE(RUN_OWNER(s))+48) || coreState(RUN_OWNER(s))!=1) return -1;
    RUN_OWNER(s)=0;
    return RUN_RESULT(s);
}
// CPU0 issues each handle at most once per batch. State 3 owns the
// selected context until the issuing CPU observes state 1 again.
U virel_u64_3_dispatchCore(U i,U task,U ticks) {
    if(!i||i>3||coreState(i)!=1||WORD(CORE(i)+48)||!taskSlot(task)) return 0;
    WORD(CORE(i)+16)=task;
    WORD(CORE(i)+24)=ticks;
    WORK_START(i)=workClock();
    __asm__ volatile("stlr %0,[%1]; dsb ish; sev"::"r"(3UL),"r"(CORE(i)):"memory");
    return 1;
}
U virel_i64_1_joinCore(U i) {
    if(!i||i>3) return -1;
    while(coreState(i)==3) waitWorker(i,3);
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
    return addr>=POOL&&addr<POOL+EXTENTS*BLOCK?addr:0;
}
U virel_u64_2_messageRead(U handle,U index) {
    if(index>=4096) return 4096;
    U addr=messagePage(handle,1+index/512);
    if(!addr) return 4096;
    U value=WORD(addr+(index%512)*8);
    return value<=(index?255:4095)?value:4096;
}
U virel_u64_3_messageWrite(U handle,U index,U value) {
    if(index>=4096||value>(index?255:4095)) return 0;
    U addr=messagePage(handle,1+index/512);
    if(!addr) return 0;
    WORD(addr+(index%512)*8)=value;
    return 1;
}

// Copy one page between a process-owned staging page and its private region.
// Sample the index once. A staged value is never used as a physical address.
U virel_u64_2_regionPage(U handle,U op) {
    U s=taskSlot(handle),control=messagePage(handle,1),buffer=messagePage(handle,2);
    if(!s||!control||!buffer||WORD(CONTEXT(s)+872)) return 0;
    U n=WORD(control);
    if(n>=32*512) return 0;
    U descriptor;
    if(op==235 || op==236) {
        if(n/512>=RESERVED_BLOCKS(s)) return 0;
        if(op==235 && !SPARSE(s,n/512)) { clearWords(buffer,4096); return 1; }
        if(!commitSparse(s,n/512)) return 0;
        descriptor=SPARSE(s,n/512);
    } else if(op==64 || op==65) {
        descriptor=REGION(s,n/512);
        if(!descriptor) return 0;
    } else return 0;
    U addr=(descriptor&0x0000ffffffe00000UL)+(n%512)*4096;
    U read=op==64||op==235;
    U dst=read?buffer:addr,src=read?addr:buffer;
    for(U off=0;off<4096;off+=8) WORD(dst+off)=WORD(src+off);
    return 1;
}
