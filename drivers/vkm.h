#include "../modules/format.h"
// Boot arena. The boot catalog and images become RO+XN at vkPrepare.
// The mutable graph and tables are RW+XN. Code has no second RW alias.
#define VK_STATE 0x45600000UL
#define VK_GATE WORD(VK_STATE)
#define VK_KEY_PORT WORD(VK_STATE+16)
#define VK_PTR_PORT WORD(VK_STATE+24)
#define VK_GRAPH ((VkGraph *)(VK_STATE+0x3000))
#define VK_TABLE (VK_STATE+0x2000)
#define VK_COUNT WORD(VK_STATE+0xf000)
#define VK_IMAGE(i) (VK_STATE+0x10000+((i)-1)*0x6000UL)
#define VK_CODE(i) (VK_STATE+0x100000+((i)-1)*VK_TEXT)
#define VK_L2 WORD(TABLES+8192+43*8)
#define VK_BUSY (1UL<<63)
#define VK_LIVE (1UL<<62)
_Static_assert(sizeof(VkGraph)<=0xc000,"VKM graph overlaps image directory");
_Static_assert(VK_IMAGE(VK_MAX)+256+VK_TEXT<=VK_CODE(1),"VKM staging overlap");
_Static_assert(VK_CODE(VK_MAX)+VK_TEXT<=POOL,"VKM code overlaps physical allocator");
typedef U (*VkQueueOp)(U,U);
typedef U (*VkmHandler)(U,VkQueueOp,VkQueueOp);
static void vkPrepare(void) {
    for(U i=0;i<512;i++) {
        U pa=VK_STATE+i*4096;
        U flags=i<15?0x707UL:0x787UL;
        WORD(VK_TABLE+i*8)=pa>=VK_CODE(1)?0:pa|flags|NX;
    }
    VK_L2=0;
    invalidate();
    VK_L2=VK_TABLE|3;
    invalidate();
    VK_KEY_PORT=0;
    VK_PTR_PORT=0;
    VK_GATE=0;
    WORD(VK_STATE+8)=0;
}
static void vkProtect(U slot,U size,U flags) {
    U code=VK_CODE(slot),leaf=VK_TABLE+8*((code-VK_STATE)>>12);
    for(U i=0;i<size;i+=4096) WORD(leaf+(i>>12)*8)=0;
    invalidate();
    if(!flags) return;
    for(U i=0;i<size;i+=4096) WORD(leaf+(i>>12)*8)=(code+i)|flags;
    invalidate();
}
static U vkCatalog(void) {
    U count=VK_COUNT;
    if(!count || count>VK_MAX) return 0;
    VK_GRAPH->count=count;
    for(U slot=1;slot<=count;slot++) {
        U image=VK_IMAGE(slot);
        if(!vkDecode((const volatile U *)image,WORD(image-8),VK_CODE(slot),
                     VK_GRAPH->nodes+slot)) return 0;
    }
    return 1;
}
static void vkClear(U slot) {
    VkNode *n=VK_GRAPH->nodes+slot;
    U length=(n->bytes+4095)&~4095UL;
    vkProtect(slot,length,0x707UL|NX);
    for(U i=0;i<length;i+=8) WORD(VK_CODE(slot)+i)=0;
    vkProtect(slot,length,0);
    n->ready=0;
}
// Only called while the exclusive lifecycle or call gate is held.
static U vkInput(VkNode *n,U id,U arg) {
    __asm__ volatile("isb":::"memory");
    return ((VkmHandler)n->entry[id-1])(arg,
        (VkQueueOp)n->imports[0].first,(VkQueueOp)n->imports[0].second);
}
static U vkStart(U slot) {
    VkNode *n=VK_GRAPH->nodes+slot;
    U code=VK_CODE(slot),src=VK_IMAGE(slot)+n->header;
    U length=(n->bytes+4095)&~4095UL;
    vkProtect(slot,length,0x707UL|NX);
    for(U i=0;i<n->bytes;i+=4) AT(W,code+i)=AT(W,src+i);
    // Pad with UDF, never execute stale bytes in the final page.
    for(U i=n->bytes;i<length;i+=4) AT(W,code+i)=0;
    U ctr;
    __asm__ volatile("mrs %0,ctr_el0":"=r"(ctr));
    for(U i=0;i<length;i+=4UL<<((ctr>>16)&15))
        __asm__ volatile("dc cvau,%0"::"r"(code+i):"memory");
    __asm__ volatile("dsb ish; ic ialluis; dsb ish; isb":::"memory");
    vkProtect(slot,length,0x787UL|(1UL<<54));
    U ok=n->abi==2 ? ((U (*)(void))n->entry[0])() :
        ((U (*)(const VkImport *,U))n->entry[0])(n->imports,n->count);
    U initialized=ok==1;
    if(initialized && n->id==1) {
        // Reuse only ports previously identified by the FDT input probe.
        if(VK_KEY_PORT && vkInput(n,3,VK_KEY_PORT)!=1) ok=0;
        if(ok && VK_PTR_PORT && vkInput(n,3,VK_PTR_PORT)!=2) ok=0;
    }
    if(ok!=1) {
        // ABI 3 exit must tolerate partial init. An unsuccessful exit pins
        // the whole dependency chain. Legacy init has no side effects.
        if((n->abi==3 || initialized) && !((U (*)(void))n->entry[1])()) return 2;
        vkClear(slot);
        return 0;
    }
    n->ready=1;
    return 1;
}
static U vkStop(U slot) {
    VkNode *n=VK_GRAPH->nodes+slot;
    if(!((U (*)(void))n->entry[1])()) return 0;
    vkClear(slot);
    return 1;
}
#include "../modules/lifecycle.h"
// The device adapter owns ID 1. It cannot choose an arbitrary EL1 target.
static U vkCall(U id,U arg) {
    if((id!=3 && id!=4) || !vkClaim(VK_LIVE,VK_LIVE+1)) return 0;
    U slot=vkFind(VK_GRAPH,1),result=0;
    VkNode *n=VK_GRAPH->nodes+slot;
    if(slot && n->ready) {
        result=vkInput(n,id,arg);
        if(id==3 && result==1) VK_KEY_PORT=arg;
        if(id==3 && result==2) VK_PTR_PORT=arg;
    }
    vkPublish(VK_LIVE);
    return result;
}
