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
    return 0;
}
