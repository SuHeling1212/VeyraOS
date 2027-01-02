// Exercise production dependency and transaction code with instrumented
// init/exit hooks. No ARM execution or device completion is implied.
#include <pthread.h>
#include <assert.h>
#include <string.h>
typedef unsigned long U;
#include "../modules/graph.h"
static VkGraph graph;
static U gate,failStart,failStop,unsafeStart,starts,stops;
#define VK_GRAPH (&graph)
#define VK_GATE gate
#define VK_LIVE (1UL<<62)
#define VK_BUSY (1UL<<63)
#define NODE(i) graph.nodes[i]
static U vkCatalog(void) { return 1; }
static U vkStart(U slot) {
    VkNode *n=&NODE(slot);
    assert(!n->ready);
    for(U i=0;i<n->count;i++) {
        U key=vkFind(&graph,n->needs[i].id);
        assert(key && NODE(key).ready);
        assert(n->imports[i].first==NODE(key).entry[2]);
        assert(n->imports[i].second==NODE(key).entry[3]);
    }
    if(slot==failStart) return unsafeStart?2:0;
    starts++;
    n->ready=1;
    return 1;
}
static U vkStop(U slot) {
    assert(vkCanStop(&graph,slot));
    if(slot==failStop) return 0;
    stops++;
    NODE(slot).ready=0;
    return 1;
}
#include "../modules/lifecycle.h"
static void *contend(void *unused) {
    (void)unused;
    for(int i=0;i<10000;i++) {
        assert(!vkPin(VK_INPUT_PIN));
        if(vkPin(VK_AMD_PIN)) {
            assert(!vkPin(VK_AMD_PIN) && !vkUnload());
            vkUnpin(VK_AMD_PIN);
        }
        assert(!vkUnload() && !vkLoad());
        assert(!vkDisable(101) && !vkEnable(101));
    }
    return 0;
}
static void reset(U count) {
    memset(&graph,0,sizeof graph);
    gate=failStart=failStop=unsafeStart=starts=stops=0;
    graph.count=count;
    for(U i=1;i<=count;i++) {
        NODE(i).id=i+100;
        NODE(i).version=2;
        NODE(i).entry[2]=i*8;
        NODE(i).entry[3]=i*8+4;
    }
}
static void needs(U a,U b) {
    NODE(a).needs[NODE(a).count++]=(VkNeed){100+b,1};
}
static void diamond(void) {
    reset(5);
    needs(1,3); needs(1,2); needs(2,4); needs(3,4);
}
int main(void) {
    reset(0); assert(!vkLoad());
    reset(2); needs(1,3); assert(vkPlan(&graph)==VK_MISSING && !vkLoad());
    NODE(1).needs[0]=(VkNeed){102,3};
    assert(vkPlan(&graph)==VK_VERSION && !vkLoad());
    reset(2); NODE(2).id=101; assert(vkPlan(&graph)==VK_DUPLICATE && !vkLoad());
    reset(2); needs(1,2); needs(1,2); assert(vkPlan(&graph)==VK_DUPLICATE && !vkLoad());
    reset(1); needs(1,1); assert(vkPlan(&graph)==VK_CYCLE && !vkLoad());
    diamond(); needs(4,1); assert(vkPlan(&graph)==VK_CYCLE && !vkLoad() && !starts);
    for(U failed=1;failed<=5;failed++) {
        diamond(); failStart=failed;
        assert(!vkLoad() && !gate && starts==stops);
        for(U i=1;i<=5;i++) assert(!NODE(i).ready);
    }
    diamond();
    assert(vkLoad() && !vkDisable(104) && !vkDisable(102) && !vkEnable(101));
    assert(vkDisable(101) && vkDisable(102) && vkDisable(103) && vkDisable(104));
    failStart=1;
    assert(!vkEnable(101) && NODE(5).ready && starts==stops+1);
    failStart=0;
    assert(vkEnable(101) && starts==stops+5);
    assert(vkPin(VK_INPUT_PIN));
    pthread_t workers[4];
    for(int i=0;i<4;i++) assert(!pthread_create(&workers[i],0,contend,0));
    for(int i=0;i<4;i++) assert(!pthread_join(workers[i],0));
    assert(!vkPin(0) && !vkPin(3) && !vkPin(VK_LIVE) && !vkPin(VK_BUSY));
    assert(vkPin(VK_AMD_PIN));
    vkUnpin(VK_INPUT_PIN);
    assert(!vkUnload() && !vkDisable(101));
    vkUnpin(VK_AMD_PIN);
    assert(vkUnload() && !gate && starts==stops);
    reset(VK_MAX);
    for(U i=1;i<VK_MAX;i++) needs(i,i+1);
    assert(vkLoad() && starts==VK_MAX && !vkDisable(100+VK_MAX));
    assert(vkUnload() && stops==VK_MAX);
    diamond(); failStart=1; unsafeStart=1;
    assert(!vkLoad() && gate==VK_BUSY && NODE(4).ready);
    diamond(); failStop=1;
    assert(vkLoad() && !vkUnload() && gate==VK_BUSY && NODE(1).ready && NODE(4).ready);
    assert(!vkLoad() && !vkUnload());
}
