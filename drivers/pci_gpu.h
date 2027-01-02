// Optional modern VirtIO PCI transport on the QEMU virt low ECAM profile.
// Invoked only after validating the FDT's PCI host bridge. All BARs and host
// visible memory remain EL1-only and non-executable.
#define PCI_ECAM 0x3f000000UL
#define PCI_MMIO_START 0x10000000UL
#define PCI_MMIO_END 0x3eff0000UL
#define GPU_PCI_COMMON AT(U,GPU_CTRL+792)
#define GPU_PCI_NOTIFY AT(U,GPU_CTRL+800)
#define GPU_PCI_ISR AT(U,GPU_CTRL+808)
#define GPU_PCI_DEV AT(U,GPU_CTRL+816)
#define GPU_HOSTMEM AT(U,GPU_CTRL+824)
#define GPU_HOSTMEM_SIZE AT(U,GPU_CTRL+832)
#define GPU_VERSION AT(W,GPU_CTRL+840)

#include "pci.h"
U virel_u64_1_amdCandidate(U ecam) {
    if(ecam!=PCI_ECAM) return 0;
    for(U addr=PCI_ECAM;addr<0x40000000UL;addr+=BLOCK)
        WORD(TABLES+4096+8*(addr>>21))=addr|0x401UL|NX;
    invalidate();
    U p=pciFind(ecam,0x73ff1002U,0xff0000,0x030000);
    if(!p) return 0;
    return 1 | (pciInterruptCap(p,5)?2:0) | (pciInterruptCap(p,17)?4:0);
}
static U pciGpuTransport(U ecam) {
    if(ecam!=PCI_ECAM) return 0;
    // Low PCI MMIO/ECAM virtual mappings, EL1-only Device-nGnRE and XN.
    // The board is explicitly booted with highmem-ecam/mmio disabled.
    for(U addr=PCI_MMIO_START;addr<0x40000000UL;addr+=BLOCK)
        WORD(TABLES+4096+8*(addr>>21))=addr|0x401UL|NX;
    invalidate();
    U pci=pciFind(ecam,0x10501af4U,0,0);
    // The current BAR allocator owns only the dedicated QEMU root bus.
    if(!pci || pci>=ecam+0x100000) return 0;
    AT(H,pci+4)=0;
    U cursor=PCI_MMIO_START,bar[6]={0},sizes[6]={0};
    for(U i=0;i<6;i++) {
        U reg=pci+16+4*i;
        W original=AT(W,reg);
        if(original&1) continue; // no I/O BARs
        AT(W,reg)=0xffffffffu;
        W mask=AT(W,reg);
        U span=0;
        int wide=(original&6)==4;
        if(wide) {
            if(i==5) return 0;
            AT(W,reg+4)=0xffffffffu;
            U high=AT(W,reg+4);
            span=~((high<<32)|(mask&0xfffffff0U))+1;
        } else if(mask&0xfffffff0U) span=(W)(~(mask&0xfffffff0U)+1);
        if(!span) { AT(W,reg)=original; if(wide) { AT(W,reg+4)=0;i++; } continue; }
        if(span>0x20000000UL || (span&(span-1))) return 0;
        cursor=(cursor+span-1)&~(span-1);
        if(cursor>=PCI_MMIO_END || span>PCI_MMIO_END-cursor) return 0;
        bar[i]=cursor; sizes[i]=span;
        AT(W,reg)=(W)cursor|(original&15);
        if(wide) { AT(W,reg+4)=0;i++; }
        cursor+=span;
    }
    U common=0,notify=0,isr=0,dcfg=0,host=0,hostsize=0;
    W multiplier=0;
    U cap=AT(B,pci+0x34)&~3U;
    for(U n=0;n<48 && cap>=0x40 && cap<0xf0;n++) {
        U c=pci+cap;
        U next=AT(B,c+1)&~3U;
        if(AT(B,c)==9 && AT(B,c+2)>=16) {
            U kind=AT(B,c+3),b=AT(B,c+4);
            U offset=AT(W,c+8),length=AT(W,c+12);
            if(kind==8 && AT(B,c+2)>=24) {
                offset|=(U)AT(W,c+16)<<32;
                length|=(U)AT(W,c+20)<<32;
            }
            if(b<6 && pciBarRange(bar[b],sizes[b],offset,length)) {
                U at=bar[b]+offset;
                if(kind==1 && length>=56) common=at;
                if(kind==2 && AT(B,c+2)>=20 && length>=2) { notify=at; multiplier=AT(W,c+16); }
                if(kind==3 && length>=1) isr=at;
                if(kind==4 && length>=16) dcfg=at;
                if(kind==8 && AT(B,c+5)==1 && length>=4096) { host=at; hostsize=length; }
            }
        }
        if(next==cap) break;
        cap=next;
    }
    if(!common||!notify||!isr||!dcfg||!host||!hostsize) return 0;
    AT(H,pci+4)=6;
    clearWords(GPU_CTRL,4096);
    AT(B,common+20)=0;
    fence();
    AT(B,common+20)=3;
    AT(W,common)=1;
    if(!(AT(W,common+4)&1)) return 0;
    AT(W,common+8)=1; AT(W,common+12)=1;
    AT(W,common)=0;
    if((AT(W,common+4)&25)!=25) return 0;
    AT(W,common+8)=0; AT(W,common+12)=25;
    AT(B,common+20)=11;
    fence();
    if(!(AT(B,common+20)&8)) return 0;
    AT(H,common+22)=0;
    if(AT(H,common+24)<8 || AT(H,common+28)!=0) return 0;
    AT(H,common+24)=8;
    AT(H,common+26)=0xffff;
    AT(U,common+32)=GPU_CTRL;
    AT(U,common+40)=GPU_CTRL+256;
    AT(U,common+48)=GPU_CTRL+512;
    fence();
    AT(H,common+28)=1;
    GPU_PCI_COMMON=common;
    GPU_PCI_NOTIFY=notify+(U)AT(H,common+30)*multiplier;
    GPU_PCI_ISR=isr;GPU_PCI_DEV=dcfg;
    GPU_HOSTMEM=host;GPU_HOSTMEM_SIZE=hostsize;
    AT(U,GPU_CTRL+768)=pci; AT(W,GPU_CTRL+784)=25;
    AT(B,common+20)=15;
    fence();
    return 1;
}
static void gpuNotify(U dev) {
    if(GPU_PCI_COMMON) AT(H,GPU_PCI_NOTIFY)=0;
    else REG(80)=0;
}
static void gpuAck(U dev) {
    if(GPU_PCI_COMMON) { B pending=AT(B,GPU_PCI_ISR); (void)pending; }
    else REG(100)=REG(96);
}
static void gpuReset(U dev) {
    if(GPU_PCI_COMMON) AT(B,GPU_PCI_COMMON+20)=0;
    else REG(112)=0;
    AT(U,GPU_CTRL+768)=0;
}
static W gpuCapsetCount(U dev) {
    return GPU_PCI_COMMON?AT(W,GPU_PCI_DEV+12):REG(268);
}
