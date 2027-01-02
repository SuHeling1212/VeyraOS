#include "abi.h"
// Freestanding AAPCS64, no static storage. All queue state belongs to EL1.
typedef unsigned long U;
typedef unsigned int W;
typedef unsigned short H;
typedef unsigned char B;
#define REG(x) AT(W,dev+(x))
#define fence() __asm__ volatile("dmb sy" ::: "memory")
#define AT(t,p) (*(volatile t *)(p))
U vkm_post(U queue,U id) {
    H idx=AT(H,queue+258);
    AT(H,queue+260+2*(idx%8))=id;
    fence();
    AT(H,queue+258)=idx+1;
    fence();
    return 1;
}
U vkm_bind(U dev,U q) {
    REG(48)=0;
    if(REG(52)<8 || REG(68)) return 0;
    REG(56)=8;
    REG(128)=q; REG(132)=0;
    REG(144)=q+256; REG(148)=0;
    REG(160)=q+512; REG(164)=0;
    fence();
    REG(68)=1;
    return 1;
}

U vkm_init(const VkImport *imports,U count) {
    (void)imports;
    return count==0;
}
U vkm_exit(void) { return 1; }
