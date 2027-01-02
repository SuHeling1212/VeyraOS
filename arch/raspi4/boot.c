#include "../../drivers/v3d_fdt.h"
typedef unsigned long U;
#define PAGE 4096UL
#define BLOCK 0x200000UL
#define LOAD 0x40080000UL
#define PHYS_BASE 0x20000000UL
#define PHYS_LOAD 0x20080000UL
#define TABLES 0x25000000UL
#define TREE 0x25200000UL
#define INFO 0x25300000UL
#define UXN (1UL<<54)
#define NX (3UL<<53)
#define WORD(addr) (*(volatile U *)(addr))
#define UART_PHYS 0xfe201000UL
#define UART_ALIAS 0x09000000UL
extern const V3Byte pi_payload_start[],pi_payload_end[];
void *memset(void *dest,int byte,__SIZE_TYPE__ size) {
    volatile V3Byte *p=dest;
    for(__SIZE_TYPE__ i=0;i<size;i++)p[i]=(V3Byte)byte;
    return dest;
}
void *memcpy(void *dest,const void *src,__SIZE_TYPE__ size) {
    volatile V3Byte *to=dest;
    const V3Byte *from=src;
    for(__SIZE_TYPE__ i=0;i<size;i++)to[i]=from[i];
    return dest;
}
static void put(V3Byte b) {
    volatile unsigned *uart=(volatile unsigned *)UART_PHYS;
    for(U tries=0;tries<1000000;tries++)if(!(uart[6]&32)){uart[0]=b;return;}
}
static void stop(const char *message) {
    while(*message)put((V3Byte)*message++);
    for(;;)__asm__ volatile("wfe");
}
static void copy(volatile V3Byte *to,const V3Byte *from,U size) {
    for(U i=0;i<size;i++)to[i]=from[i];
}
static void sync_code(U start,U size) {
    // Clean copied machine code to PoU before invalidating instruction cache.
    U ctr;__asm__ volatile("mrs %0,ctr_el0":"=r"(ctr));
    U d=4UL<<((ctr>>16)&15),i=4UL<<(ctr&15);
    for(U a=start&~(d-1);a<start+size;a+=d)
        __asm__ volatile("dc cvau,%0"::"r"(a):"memory");
    __asm__ volatile("dsb ish":::"memory");
    for(U a=start&~(i-1);a<start+size;a+=i)
        __asm__ volatile("ic ivau,%0"::"r"(a):"memory");
    __asm__ volatile("dsb ish; isb":::"memory");
}
__attribute__((noreturn)) static void translation(void) {
    U root=TABLES,low=root+PAGE,ram=low+PAGE,uart=ram+PAGE,stack=uart+PAGE;
    for(U p=root;p<stack+PAGE;p+=8)WORD(p)=0;
    WORD(root)=low|3;WORD(root+8)=ram|3;
    // Boot instructions and payload source are read-only for the few
    // instructions after MMU enable. Never expose the low map to EL0.
    WORD(low)=UXN|0x785UL;
    WORD(low+8*(UART_ALIAS/BLOCK))=uart|3;
    WORD(uart)=UART_PHYS|NX|0x403UL;
    // Preserve Virel's fixed virtual ABI while using verified low physical RAM.
    // Map only the needed physical windows, not the whole device address space.
    for(U k=0;k<5;k++)WORD(ram+k*8)=(PHYS_BASE+k*BLOCK)|UXN|0x785UL;
    WORD(ram+7*8)=stack|3;
    for(U k=256;k<512;k++)WORD(stack+k*8)=(0x20e00000UL+k*PAGE)|NX|0x707UL;
    for(U k=16;k<=24;k++)WORD(ram+k*8)=(PHYS_BASE+k*BLOCK)|NX|0x705UL;
    for(U k=32;k<36;k++)WORD(ram+k*8)=(PHYS_BASE+k*BLOCK)|NX|0x705UL;
    WORD(ram+40*8)=TABLES|NX|0x705UL;
    WORD(ram+41*8)=TREE|NX|0x785UL; // FDT and handoff are read-only.
    U ctl,mair=0xff04, tcr=(2UL<<32)|(2UL<<30)|(1UL<<23)|(25UL<<16)|(3UL<<12)|(1UL<<10)|(1UL<<8)|25;
    __asm__ volatile("mrs %0,sctlr_el1":"=r"(ctl));
    // WXN and translation. Do not enable any interrupt controller.
    ctl|=(1UL<<19)|1;
    __asm__ volatile("msr mair_el1,%0; msr tcr_el1,%1; msr ttbr0_el1,%2; msr ttbr1_el1,xzr;"
                     "dsb sy; tlbi vmalle1; dsb ish; isb; msr sctlr_el1,%3; isb; br %4"
                     ::"r"(mair),"r"(tcr),"r"(root),"r"(ctl),"r"(LOAD):"memory");
    __builtin_unreachable();
}
void pi_boot(U fdt) {
    U ctl;__asm__ volatile("mrs %0,sctlr_el1":"=r"(ctl));
    if(ctl&1)stop("Pi4 requires MMU off\r\n");
    if((fdt&7)||fdt<0x100||fdt>0x3ff00000UL)stop("Pi4 invalid FDT pointer\r\n");
    const V3Byte *source=(const V3Byte *)fdt;
    if(v3be(source)!=0xd00dfeedU)stop("Pi4 FDT magic\r\n");
    V3Word size=v3be(source+4);
    if(size<40||size>1048576|| (fdt<0x80000UL && fdt+size>0x70000UL))stop("Pi4 FDT size or bootstrap stack overlap\r\n");
    V3Description d;
    int found=v3discover(source,size,&d);
    if(found<0||d.board!=4)stop("Pi4 incompatible device description\r\n");
    if(fdt<PI_ARENA_HI&&PI_ARENA_LO<fdt+size)stop("Pi4 FDT overlaps runtime arena\r\n");
    if(!d.ramWindow)stop("Pi4 runtime arena unavailable; requires unreserved firmware RAM\r\n");
    U bytes=(U)(pi_payload_end-pi_payload_start);
    if(!bytes||bytes>0x800000UL||(bytes&3))stop("Pi4 payload extent\r\n");
    copy((volatile V3Byte *)TREE,source,size);
    copy((volatile V3Byte *)PHYS_LOAD,pi_payload_start,bytes);
    WORD(INFO)=4;WORD(INFO+8)=size;WORD(INFO+16)=found==1;
    WORD(INFO+24)=d.generation;WORD(INFO+32)=d.enabled;
    WORD(INFO+40)=d.hub.base;WORD(INFO+48)=d.hub.size;
    WORD(INFO+56)=d.core.base;WORD(INFO+64)=d.core.size;
    WORD(INFO+72)=d.sms.base;WORD(INFO+80)=d.sms.size;
    WORD(INFO+88)=d.irqCells;WORD(INFO+96)=d.hasClock;WORD(INFO+104)=d.hasPower;
    sync_code(PHYS_LOAD,bytes);
    translation();
}
