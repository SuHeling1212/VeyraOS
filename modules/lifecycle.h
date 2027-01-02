// VK_GATE is a single shared atomic word. All executable-page changes
// are exclusive with both module calls and other lifecycle operations.
static int vkClaim(U expected,U next) {
    return __atomic_compare_exchange_n(&VK_GATE,&expected,next,0,
                                       __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
}
static void vkPublish(U value) {
    __atomic_store_n(&VK_GATE,value,__ATOMIC_RELEASE);
}
static U vkLoad(void) {
    if(!vkClaim(0,VK_BUSY)) return 0;
    if(!vkStart(2) || !vkStart(1)) {
        if(VK_READY(2) && !vkStop(2)) return 0;
        vkPublish(0);
        return 0;
    }
    vkPublish(VK_LIVE);
    return 1;
}
static U vkUnload(void) {
    if(!vkClaim(VK_LIVE,VK_BUSY)) return 0;
    if(!vkStop(1) || !vkStop(2)) return 0;
    vkPublish(0);
    return 1;
}
