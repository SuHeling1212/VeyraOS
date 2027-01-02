#include "abi.h"
// Read-only PCI identification. This module never enables memory decoding,
// bus mastering or interrupts. Only the kernel supplies an ECAM address.
typedef unsigned long U;
typedef unsigned int W;
#define CFG(off) (*(volatile W *)(p+(off)))
U vkm_init(const VkImport *imports,U count) {
    (void)imports;
    return count==0;
}
U vkm_exit(void) { return 1; } // No retained mappings or device state.
U vkm_probe(U p) {
    if(p<0x3f000000UL || p>=0x40000000UL || (p&4095)) return 0;
    if(CFG(0)!=0x73ff1002U || (CFG(12)&0x007f0000U)) return 0;
    W info=CFG(8);
    if((info>>24)!=3 || CFG(0)!=0x73ff1002U) return 0;
    return 256UL|(info&255);
}
// Return a bus address, never a CPU pointer. Skip high halves of BAR pairs.
U vkm_bar(U p,U index) {
    if(index>=6 || !vkm_probe(p)) return 0;
    for(U i=0;i<=index;i++) {
        W low=CFG(16+4*i);
        if(low&1) continue;
        W type=low&6;
        if(type!=0 && type!=4) return 0;
        if(type==4 && i==5) return 0;
        if(i==index) {
            U address=low&~15U;
            if(type==4) address|=(U)CFG(20+4*i)<<32;
            if(CFG(16+4*i)!=low || !vkm_probe(p)) return 0;
            return address;
        }
        if(type==4) i++;
    }
    return 0;
}
