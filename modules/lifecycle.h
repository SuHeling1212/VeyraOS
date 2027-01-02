// The shared gate protects the plan, every call and all permission changes.
// A reset timeout leaves VK_BUSY latched. Code and DMA resources stay pinned.
static int vkClaim(U expected,U next) {
    return __atomic_compare_exchange_n(&VK_GATE,&expected,next,0,
                                       __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
}
static void vkPublish(U value) {
    __atomic_store_n(&VK_GATE,value,__ATOMIC_RELEASE);
}
static U vkReverse(U mask) {
    for(U i=VK_GRAPH->count;i;i--) {
        U slot=VK_GRAPH->order[i-1];
        if(!(mask&(1UL<<slot)) || !VK_GRAPH->nodes[slot].ready) continue;
        if(!vkCanStop(VK_GRAPH,slot) || !vkStop(slot)) return 0;
    }
    return 1;
}
// Only unwind modules started by this transaction. State 2 indicates a
// partially initialized provider that could not be quiesced safely.
static U vkForward(U mask,U prior) {
    U started=0;
    for(U i=0;i<VK_GRAPH->count;i++) {
        U slot=VK_GRAPH->order[i];
        if(!(mask&(1UL<<slot)) || VK_GRAPH->nodes[slot].ready) continue;
        U state=vkStart(slot);
        if(state!=1) {
            if(!state && vkReverse(started)) vkPublish(prior);
            return 0;
        }
        started|=1UL<<slot;
    }
    vkPublish(VK_LIVE);
    return 1;
}
static U vkLoad(void) {
    if(!vkClaim(0,VK_BUSY)) return 0;
    if(!vkCatalog() || vkPlan(VK_GRAPH)!=VK_OK) {
        vkPublish(0);
        return 0;
    }
    return vkForward(~0UL,0);
}
static U vkUnload(void) {
    if(!vkClaim(VK_LIVE,VK_BUSY) || !vkReverse(~0UL)) return 0;
    vkPublish(0);
    return 1;
}
static U vkDisable(U id) {
    if(!vkClaim(VK_LIVE,VK_BUSY)) return 0;
    U slot=vkFind(VK_GRAPH,id);
    if(!vkCanStop(VK_GRAPH,slot)) {
        vkPublish(VK_LIVE);
        return 0;
    }
    if(!vkStop(slot)) return 0;
    vkPublish(VK_LIVE);
    return 1;
}
static U vkEnable(U id) {
    if(!vkClaim(VK_LIVE,VK_BUSY)) return 0;
    U slot=vkFind(VK_GRAPH,id);
    if(!slot || VK_GRAPH->nodes[slot].ready) {
        vkPublish(VK_LIVE);
        return 0;
    }
    // Reverse topological traversal marks all transitive providers.
    U mask=1UL<<slot;
    for(U i=VK_GRAPH->count;i;i--) {
        U k=VK_GRAPH->order[i-1];
        if(mask&(1UL<<k)) mask|=VK_GRAPH->nodes[k].providers;
    }
    return vkForward(mask,VK_LIVE);
}
