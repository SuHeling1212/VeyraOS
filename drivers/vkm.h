#include "../modules/format.h"
// Two EL1 slots for the trusted boot loader. The entire extent is excluded
// from POOL. No EL0 address, disk object or caller-selected entry point.
#define VK_STATE 0x45600000UL
#define VK_CODE (VK_STATE+4096*(slot==1?1:3))
#define VK_IMAGE (VK_STATE+65536*slot)
#define VK_GATE WORD(VK_STATE)
#define VK_EXPORT(n,k) WORD(VK_STATE+64*(n)+8*(k))
#define VK_ENTRY(k) VK_EXPORT(slot,k)
#define VK_READY(n) VK_EXPORT(n,0)
#define VK_L2 WORD(TABLES+8192+43*8)
#define VK_BUSY (1UL<<63)
#define VK_LIVE (1UL<<62)
typedef U (*VkQueueOp)(U,U);
typedef U (*VkmHandler)(U,VkQueueOp,VkQueueOp);
static void vkPublish(U value);
static void vkProtect(U slot,int executable) {
    // Whole block RX would include writable state. Split into 4K leaves.
    U table=VK_STATE+8192;
    WORD(table+8*((VK_CODE-VK_STATE)>>12))=0;
    invalidate();
    WORD(table+8*((VK_CODE-VK_STATE)>>12))=VK_CODE | (executable ? 0x787UL|(1UL<<54) : 0x707UL|(3UL<<53));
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
    VK_READY(1)=VK_READY(2)=0;
    vkPublish(0);
}
static void vkClear(U slot) {
    vkProtect(slot,0);
    for(U i=0;i<4096;i+=8) WORD(VK_CODE+i)=0;
    for(U i=1;i<=4;i++) VK_ENTRY(i)=0;
    VK_READY(slot)=0;
}
// All lifecycle operations hold VK_BUSY across both slots. A failed
// teardown retains the dependency and leaves the gate quarantined.
static U vkStart(U slot) {
    if(VK_READY(slot) || (slot==1 && !VK_READY(2))) return 0;
    U entries[4];
    if(!vkResolve((volatile U *)VK_IMAGE,WORD(VK_IMAGE-8),VK_CODE,entries,slot)) goto fail;
    U size=WORD(VK_IMAGE+40);
    for(U i=0;i<4;i++) VK_ENTRY(i+1)=entries[i];
    for(U i=0;i<size;i+=4) AT(W,VK_CODE+i)=AT(W,VK_IMAGE+112+i);
    U ctr;
    __asm__ volatile("mrs %0,ctr_el0":"=r"(ctr));
    for(U i=0;i<size;i+=4UL<<((ctr>>16)&15))
        __asm__ volatile("dc cvau,%0"::"r"(VK_CODE+i):"memory");
    __asm__ volatile("dsb ish; ic ialluis; dsb ish; isb":::"memory");
    vkProtect(slot,1);
    if(!((U (*)(void))VK_ENTRY(1))()) goto fail;
    VK_READY(slot)=1;
    return 1;
fail:
    vkClear(slot);
    return 0;
}
static U vkStop(U slot) {
    if(!VK_READY(slot) || (slot==2 && VK_READY(1))) return 0;
    if(!((U (*)(void))VK_ENTRY(2))()) return 0;
    vkClear(slot);
    return 1;
}
#include "../modules/lifecycle.h"
static U vkCall(U id,U arg) {
    if((id!=3 && id!=4) || !vkClaim(VK_LIVE,VK_LIVE+1)) return 0;
    __asm__ volatile("isb":::"memory");
    U result=((VkmHandler)VK_EXPORT(1,id))(arg,
        (VkQueueOp)VK_EXPORT(2,3),(VkQueueOp)VK_EXPORT(2,4));
    vkPublish(VK_LIVE);
    return result;
}
