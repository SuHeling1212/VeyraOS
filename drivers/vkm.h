#include "../modules/format.h"
// Boot arena. The boot catalog and images become RO+XN at vkPrepare.
// The mutable graph and tables are RW+XN. Code has no second RW alias.
#define VK_STATE 0x45600000UL
#define VK_INSTALLED WORD(0x45460240UL)
#define VK_GATE WORD(VK_STATE)
#define VK_KEY_PORT WORD(VK_STATE+16)
#define VK_PTR_PORT WORD(VK_STATE+24)
#define VK_GRAPH ((VkGraph *)(VK_STATE+0x3000))
#define VK_TABLE (VK_STATE+0x2000)
#define VK_COUNT WORD(VK_STATE+0xf000)
#include "../modules/pages.h"
#define VK_LENGTHS ((volatile U *)(VK_STATE+0xf008))
#define VK_OFFSETS ((volatile U *)(VK_STATE+0x1000))
#define VK_IMAGE(i) (VK_STATE+VK_OFFSETS[(i)-1])
#define VK_CODE(i) (VK_GRAPH->nodes[i].code)
#define VK_PINNED WORD(VK_STATE+32)
#define VK_INUSE WORD(VK_STATE+40)
#define VK_PEAK WORD(VK_STATE+48)
#define VK_OOM WORD(VK_STATE+56)
#define VK_L2 WORD(TABLES+8192+43*8)
#define VK_BUSY (1UL<<63)
#define VK_LIVE (1UL<<62)
_Static_assert(sizeof(VkGraph)<=0xc000,"VKM graph overlaps image directory");
_Static_assert(VK_STATE==POOL,"VKM must occupy the first split extent");
typedef U (*VkQueueOp)(U,U);
typedef U (*VkmHandler)(U,VkQueueOp,VkQueueOp);
static U vkPrepare(void) {
    U pinned=vkLayout(VK_COUNT,VK_LENGTHS,VK_OFFSETS);
    if(!pinned) {
        clearWords(VK_STATE,BLOCK);
        EXTENT_OWNER(0)=0;
        return 0;
    }
    for(U i=0;i<512;i++) {
        U pa=VK_STATE+i*4096;
        U flags=(i<15 || i>=pinned)?0x707UL:0x787UL;
        WORD(VK_TABLE+i*8)=pa|flags|NX;
    }
    VK_L2=0;
    invalidate();
    VK_L2=VK_TABLE|3;
    invalidate();
    VK_KEY_PORT=0;
    VK_PTR_PORT=0;
    VK_GATE=0;
    VK_INSTALLED=0;
    VK_PINNED=pinned;
    VK_INUSE=VK_PEAK=VK_OOM=0;
    for(U i=0;i<pinned;i++) USED(0,i/64)|=1UL<<(i%64);
    EXTENT_OWNER(0)=SPLIT;
    return 1;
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
        if(!vkDecode((const volatile U *)image,VK_LENGTHS[slot-1],0,
                     VK_GRAPH->nodes+slot)) return 0;
    }
    return 1;
}
static void vkClear(U slot) {
    VkNode *n=VK_GRAPH->nodes+slot;
    U length=(n->bytes+4095)&~4095UL;
    vkProtect(slot,length,0x707UL|NX);
    for(U i=0;i<length;i+=8) WORD(VK_CODE(slot)+i)=0;
    // Keep the common RW+XN identity mapping after scrubbing.
    freeRun(n->code,length/4096);
    VK_INUSE-=length/4096;
    for(U i=0;i<4;i++) n->entry[i]-=n->code;
    n->code=0;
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
    U length=(n->bytes+4095)&~4095UL;
    U page=vkPageRun(&USED(0,0),length/4096);
    if(page==512) { VK_OOM++; return 0; }
    U code=POOL+page*4096,src=VK_IMAGE(slot)+n->header;
    n->code=code;
    VK_INUSE+=length/4096;
    if(VK_INUSE>VK_PEAK) VK_PEAK=VK_INUSE;
    for(U i=0;i<4;i++) n->entry[i]+=code;
    // A provider may have relocated since the previous activation.
    for(U i=0;i<n->count;i++) {
        VkNode *p=VK_GRAPH->nodes+vkFind(VK_GRAPH,n->needs[i].id);
        n->imports[i].first=p->entry[2];
        n->imports[i].second=p->entry[3];
    }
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
    if(!VK_INSTALLED || (id!=3 && id!=4) || !vkPin(VK_INPUT_PIN)) return 0;
    U slot=vkFind(VK_GRAPH,1),result=0;
    VkNode *n=VK_GRAPH->nodes+slot;
    if(slot && n->ready) {
        result=vkInput(n,id,arg);
        if(id==3 && result==1) VK_KEY_PORT=arg;
        if(id==3 && result==2) VK_PTR_PORT=arg;
    }
    vkUnpin(VK_INPUT_PIN);
    return result;
}
// Bits 3 and 4 indicate an independent module match and a nonzero BAR0.
// Neither bit grants MMIO access or implies a working GPU.
static U vkAmdProbe(U p) {
    if(!VK_INSTALLED || !vkPin(VK_AMD_PIN)) return 0;
    U slot=vkFind(VK_GRAPH,3),result=0;
    VkNode *n=VK_GRAPH->nodes+slot;
    if(slot && n->ready && n->abi==3 && !n->count) {
        __asm__ volatile("isb":::"memory");
        U revision=((U (*)(U))n->entry[2])(p);
        if(revision>=256 && revision<512) {
            result=8|((revision&255)<<8);
            if(((U (*)(U,U))n->entry[3])(p,0)) result|=16;
        }
    }
    vkUnpin(VK_AMD_PIN);
    return result;
}
