// Exercise the shared lifecycle with instrumented start/stop hooks.
// No ARM code, MMIO or DMA is executed in this test.
#include <pthread.h>
#include <assert.h>
typedef unsigned long U;
static U gate,ready[3],failStart,failStop;
#define VK_GATE gate
#define VK_READY(i) ready[i]
#define VK_LIVE (1UL<<62)
#define VK_BUSY (1UL<<63)
static U vkStart(U id) {
    assert(!ready[id] && (id==2 || ready[2]));
    if(id==failStart) return 0;
    ready[id]=1;
    return 1;
}
static U vkStop(U id) {
    assert(ready[id] && (id==1 || !ready[1]));
    if(id==failStop) return 0;
    ready[id]=0;
    return 1;
}
#include "../modules/lifecycle.h"
static void *contend(void *unused) {
    (void)unused;
    for(int i=0;i<10000;i++) {
        assert(!vkUnload());
        assert(!vkLoad());
    }
    return 0;
}
int main(void) {
    for(failStart=2;failStart;failStart--) {
        assert(!vkLoad());
        assert(!gate && !ready[1] && !ready[2]);
    }
    assert(vkLoad());
    assert(vkClaim(VK_LIVE,VK_LIVE+1));
    pthread_t workers[4];
    for(int i=0;i<4;i++) assert(!pthread_create(&workers[i],0,contend,0));
    for(int i=0;i<4;i++) assert(!pthread_join(workers[i],0));
    vkPublish(VK_LIVE);
    assert(vkUnload() && !gate);
    assert(vkLoad());
    failStop=1;
    assert(!vkUnload() && gate==VK_BUSY && ready[1] && ready[2]);
    assert(!vkLoad() && !vkUnload());
}
