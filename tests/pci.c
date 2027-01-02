// Synthetic PCI configuration bytes only. No device or GPU completion model.
#include <assert.h>
#include <string.h>
typedef unsigned long U;
typedef unsigned int W;
typedef unsigned short H;
typedef unsigned char B;
#define AT(t,p) (*(volatile t *)(p))
#include "../drivers/pci.h"
static _Alignas(4096) B cfg[16<<20];
int main(void) {
    memset(cfg,255,sizeof cfg);
    U e=(U)cfg;
    AT(W,e)=1;
    AT(W,e+8)=0x06040000;
    AT(B,e+14)=1;
    AT(B,e+25)=1;
    AT(B,e+26)=1;
    U slot=e+(1<<20),p=slot+4096;
    AT(W,slot)=2;
    AT(B,slot+14)=128;
    AT(W,p)=0x73ff1002;
    AT(W,p+8)=0x03000000;
    AT(B,p+14)=0;
    assert(pciFind(e,0x73ff1002,0xff0000,0x030000)==p);
    AT(B,slot+14)=0;
    assert(!pciFind(e,0x73ff1002,0,0));
    AT(B,p+52)=64;
    AT(B,p+64)=17;
    AT(B,p+65)=64;
    assert(pciInterruptCap(p,17)==64 && !pciInterruptCap(p,5));
    AT(B,p+52)=252;
    AT(B,p+252)=17;
    assert(!pciInterruptCap(p,17));
    assert(pciBarRange(4096,4096,4092,4));
    assert(!pciBarRange(4096,4096,4092,5));
    assert(!pciBarRange(~0UL,4096,0,1));
}
