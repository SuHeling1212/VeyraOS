#include <assert.h>
typedef unsigned long U;
#include "../modules/format.h"
int main(void) {
    U h[]={0x314d4b56,2,183,1,2,16,4,12,2,4,1,0,3,8},out[4];
    assert(vkResolve(h,128,4096,out,1));
    for(U i=0;i<4;i++) assert(out[i]==4096+i*4);
    for(U n=0;n<=4210;n++) if(n!=128) assert(!vkResolve(h,n,4096,out,1));
    for(U i=0;i<14;i++) {
        U old=h[i];
        h[i]=~0UL;
        assert(!vkResolve(h,128,4096,out,1));
        h[i]=old;
    }
    h[6]=2;
    assert(!vkResolve(h,128,4096,out,1));
    h[6]=4;
    h[7]=16;
    assert(!vkResolve(h,128,4096,out,1));
    h[7]=3;
    assert(!vkResolve(h,128,4096,out,1));
    h[7]=12;
    h[3]=2;
    assert(!vkResolve(h,128,4096,out,2)); // self-dependency
    h[4]=0;
    assert(vkResolve(h,128,4096,out,2));
    assert(!vkResolve(h,128,4096,out,1));
    VkGraph graph={0};
    graph.count=2;
    VkNode *n=graph.nodes+1;
    assert(vkDecode(h,128,4096,graph.nodes+2));
    U v[32]={0x314d4b56,3,183,1,9,16,4,12,2,4,1,0,3,8,1,0,2,1};
    assert(vkDecode(v,272,8192,n) && vkPlan(&graph)==VK_OK);
    assert(n->imports[0].first==4104 && n->imports[0].second==4108);
    graph.nodes[2].ready=n->ready=1;
    assert(!vkCanStop(&graph,2) && vkCanStop(&graph,1));
    for(U i=0;i<16650;i++) if(i!=272) assert(!vkDecode(v,i,8192,n));
    for(U i=0;i<32;i++) {
        U old=v[i]; v[i]=~0UL;
        assert(!vkDecode(v,272,8192,n)); v[i]=old;
    }
    v[5]=VK_TEXT;
    assert(vkDecode(v,256+VK_TEXT,8192,n));
    assert(!vkDecode(v,256+VK_TEXT,8193,n));
    assert(!vkDecode(v,256+VK_TEXT,~4095UL,n));
    return 0;
}
