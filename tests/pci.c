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
    PciWindow window={.lo=0x1000,.hi=0x9000};
    assert(pciReserve(&window,1,0x2000,0x2000));
    assert(!pciReserve(&window,2,0x3000,0x1000));
    assert(!pciReserve(&window,2,0x8000,0x2000));
    assert(!pciAllocate(&window,2,0x3000));
    assert(pciAllocate(&window,2,0x2000)==0x4000);
    assert(pciAllocate(&window,3,0x1000)==0x1000);
    assert(!pciAllocate(&window,4,0x4000));
    PciBars device;
    AT(H,p+4)=2;
    AT(W,p+16)=0x1000;
    AT(W,p+36)=4; // invalid final 64-bit BAR
    U before=window.count;
    assert(!pciAssign(&window,&device,p));
    assert(window.count==before && AT(W,p+16)==0x1000 && AT(H,p+4)==2);
    AT(H,p+4)=6;
    assert(!pciAssign(&window,&device,p) && AT(H,p+4)==6);
}
