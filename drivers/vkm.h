#include "../modules/format.h"
// One EL1 slot for the trusted boot loader. The entire extent is excluded
// from POOL. No EL0 address, disk object or caller-selected entry point.
#define VK_STATE 0x45600000UL
#define VK_CODE  0x45601000UL
#define VK_IMAGE 0x45610000UL
#define VK_GATE WORD(VK_STATE)
#define VK_ENTRY(k) WORD(VK_STATE+8*(k))
#define VK_L2 WORD(TABLES+8192+43*8)
#define VK_BUSY (1UL<<63)
#define VK_LIVE (1UL<<62)
typedef U (*VkmHandler)(U);
static int vkClaim(U expected,U next) {
    return __atomic_compare_exchange_n(&VK_GATE,&expected,next,0,
                                       __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
}
static void vkPublish(U value) {
    __atomic_store_n(&VK_GATE,value,__ATOMIC_RELEASE);
}
static void vkProtect(int executable) {
    // Whole block RX would include writable state. Split into 4K leaves.
    U table=VK_STATE+8192;
    WORD(table+8)=0;
    invalidate();
    WORD(table+8)=VK_CODE | (executable ? 0x787UL|(1UL<<54) : 0x707UL|(3UL<<53));
    invalidate();
}
static void vkPrepare(void) {
    U table=VK_STATE+8192;
    for(U i=0;i<512;i++)
        WORD(table+i*8)=(VK_STATE+i*4096)|0x707UL|(3UL<<53);
    VK_L2=0;
    invalidate();
    VK_L2=table|3;
    invalidate();
    vkPublish(0);
}
static void vkClear(void) {
    vkProtect(0);
    for(U i=0;i<4096;i+=8) WORD(VK_CODE+i)=0;
    for(U i=1;i<=4;i++) VK_ENTRY(i)=0;
    vkPublish(0);
}
static U vkLoad(void) {
    if(!vkClaim(0,VK_BUSY)) return 0;
    U entries[4];
    if(!vkResolve((volatile U *)VK_IMAGE,WORD(VK_IMAGE-8),VK_CODE,entries)) goto fail;
    U size=WORD(VK_IMAGE+40);
    for(U i=0;i<4;i++) VK_ENTRY(i+1)=entries[i];
    for(U i=0;i<size;i+=4) AT(W,VK_CODE+i)=AT(W,VK_IMAGE+112+i);
    U ctr;
    __asm__ volatile("mrs %0,ctr_el0":"=r"(ctr));
    for(U i=0;i<size;i+=4UL<<((ctr>>16)&15))
        __asm__ volatile("dc cvau,%0"::"r"(VK_CODE+i):"memory");
    __asm__ volatile("dsb ish; ic ialluis; dsb ish; isb":::"memory");
    vkProtect(1);
    if(!((U (*)(void))VK_ENTRY(1))()) goto fail;
    vkPublish(VK_LIVE);
    return 1;
fail:
    vkClear();
    return 0;
}
static U vkUnload(void) {
    if(!vkClaim(VK_LIVE,VK_BUSY)) return 0;
    if(!((U (*)(void))VK_ENTRY(2))()) {
        // Quarantine on DMA timeout. Do not free or reuse the buffers.
        vkPublish(VK_BUSY);
        return 0;
    }
    vkClear();
    return 1;
}
static U vkCall(U id,U arg) {
    // A single reference also serializes the non-reentrant queue.
    if(!vkClaim(VK_LIVE,VK_LIVE+1)) return 0;
    __asm__ volatile("isb":::"memory");
    U result=((VkmHandler)VK_ENTRY(id))(arg);
    vkPublish(VK_LIVE);
    return result;
}
