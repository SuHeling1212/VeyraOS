// Bounded by the boot arena, not by specific device IDs. Index zero is
// reserved so a failed lookup can never alias the first installed image.
#define VK_MAX 63
#define VK_DEPS 8
#define VK_TEXT 262144UL
typedef struct { U id,minimum; } VkNeed;
#include "abi.h"
typedef struct {
    U id,version,abi,bytes,header,count,entry[4],ready,providers,code;
    VkNeed needs[VK_DEPS];
    VkImport imports[VK_DEPS];
} VkNode;
typedef struct { U count,order[VK_MAX]; VkNode nodes[VK_MAX+1]; } VkGraph;
enum { VK_OK, VK_INVALID, VK_DUPLICATE, VK_MISSING, VK_VERSION, VK_CYCLE };
static U vkFind(const VkGraph *g,U id) {
    for(U i=1;i<=g->count;i++) if(g->nodes[i].id==id) return i;
    return 0;
}
static U vkPlan(VkGraph *g) {
    if(!g->count || g->count>VK_MAX) return VK_INVALID;
    U pending[VK_MAX+1];
    for(U i=1;i<=g->count;i++) {
        VkNode *n=g->nodes+i;
        if(!n->id || !n->version || n->count>VK_DEPS) return VK_INVALID;
        if(vkFind(g,n->id)!=i) return VK_DUPLICATE;
        pending[i]=0;
        for(U d=0;d<n->count;d++) {
            VkNeed *need=n->needs+d;
            if(!need->id || !need->minimum) return VK_INVALID;
            U k=vkFind(g,need->id);
            if(!k) return VK_MISSING;
            VkNode *p=g->nodes+k;
            if(p->version<need->minimum) return VK_VERSION;
            if(pending[i]&(1UL<<k)) return VK_DUPLICATE;
            pending[i]|=1UL<<k;
            VkImport *imp=n->imports+d;
            imp->id=p->id; imp->version=p->version;
            imp->first=p->entry[2]; imp->second=p->entry[3];
        }
    }
    for(U i=1;i<=g->count;i++) g->nodes[i].providers=pending[i];
    U done=0;
    for(U j=0;j<g->count;j++) {
        U i=1;
        while(i<=g->count && ((done&(1UL<<i)) || (pending[i]&~done))) i++;
        if(i>g->count) return VK_CYCLE;
        done|=1UL<<i;
        g->order[j]=i;
    }
    return VK_OK;
}
static int vkCanStop(const VkGraph *g,U slot) {
    if(!slot || slot>g->count || !g->nodes[slot].ready) return 0;
    for(U i=1;i<=g->count;i++) {
        const VkNode *n=g->nodes+i;
        if(n->ready) for(U j=0;j<n->count;j++)
            if(n->needs[j].id==g->nodes[slot].id) return 0;
    }
    return 1;
}
