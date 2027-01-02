#include <assert.h>
#include <string.h>
typedef unsigned long U;
#include "../modules/format.h"
#include "../modules/pages.h"
int main(void) {
    U offsets[VK_MAX],sizes[VK_MAX],bits[8]={0};
    U h[32]={0x314d4b56,3,183,7,1,16,1,0,2,4,3,8,4,12};
    VkGraph g={.count=1};
    assert(vkDecode(h,272,0,&g.nodes[1]) && !vkPlan(&g));
    assert(!vkCanStop(&g,1));
    for(U i=0;i<VK_MAX;i++) sizes[i]=272;
    assert(vkLayout(VK_MAX,sizes,offsets)==16+VK_MAX);
    assert(!vkLayout(VK_MAX+1,sizes,offsets));
    assert(vkLayout(2,sizes,offsets)==18);
    assert(offsets[0]==65536 && offsets[1]==69632);
    sizes[0]=VK_TEXT+257;
    assert(!vkLayout(1,sizes,offsets));
    for(U i=0;i<8;i++) sizes[i]=VK_TEXT+256;
    assert(vkLayout(7,sizes,offsets)==471);
    assert(!vkLayout(8,sizes,offsets));
    for(U i=0;i<18;i++) bits[0]|=1UL<<i;
    U seed=7;
    for(U trial=0;trial<10000;trial++) {
        U before[8];
        for(U j=0;j<8;j++) {
            seed=seed*6364136223846793005UL+1;
            bits[j]=trial%3==0?0:seed;
        }
        bits[0]|=(1UL<<18)-1;
        memcpy(before,bits,sizeof bits);
        U n=1+trial%64;
        U pos=vkPageRun(bits,n);
        if(pos==512) {
            assert(!memcmp(bits,before,sizeof bits));
            U run=0;
            for(U i=0;i<512;i++) {
                run=(bits[i/64]&(1UL<<(i%64)))?0:run+1;
                assert(run<n);
            }
        } else {
            assert(pos>=18 && pos+n<=512);
            for(U k=pos;k<pos+n;k++) {
                U mask=1UL<<(k%64);
                assert(!(before[k/64]&mask) && (bits[k/64]&mask));
                bits[k/64]&=~mask;
            }
            assert(!memcmp(bits,before,sizeof bits));
        }
    }
    memset(bits,255,sizeof bits);
    assert(vkPageRun(bits,1)==512);
    bits[1]&=~(1UL<<63); bits[2]&=~1UL;
    assert(vkPageRun(bits,2)==127);
}
