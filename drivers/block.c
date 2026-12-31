// Single outstanding VirtIO 1.0 block request. Reserved EL1 scratch below frame pool.
typedef unsigned long U;
typedef unsigned int W;
typedef unsigned short H;
typedef unsigned char B;
#include "../arch/arm64/virt.h"
#define BASE 0x45080000UL
#define MEM(t,x) (*(volatile t *)(BASE+(x)))
#define REG(x) (*(volatile W *)(dev+(x)))
#define fence() __asm__ volatile("dmb sy" ::: "memory")
#define DATA 4096
#define CAP (128UL*1024)
U virel_u64_0_diskInit(void) {
    U dev=0xa000000;
    for(;dev<0xa004000;dev+=512)
        if(REG(0)==0x74726976 && REG(4)==2 && REG(8)==2) break;
    if(dev>=0xa004000) return 0;
    for(U i=0;i<8192;i+=8) MEM(U,i)=0;
    MEM(U,0)=dev;
    REG(112)=0;
    fence();
    REG(112)=3;
    REG(20)=1;
    if(!(REG(16)&1)) return 0;
    REG(36)=1; REG(32)=1;
    REG(20)=0;
    if(!(REG(16)&512) || (REG(16)&32)) return 0;
    REG(36)=0; REG(32)=512; // FLUSH
    REG(112)=11;
    fence();
    if(!(REG(112)&8)) return 0;
    REG(48)=0;
    if(REG(52)<8 || REG(68)!=0 || REG(256)<16) return 0;
    REG(56)=8;
    REG(128)=BASE+256; REG(132)=0;
    REG(144)=BASE+512; REG(148)=0;
    REG(160)=BASE+1024; REG(164)=0;
    fence(); REG(68)=1; REG(112)=15; fence();
    return 1;
}
static U block(U op,U bank,U offset) {
    U dev=MEM(U,0);
    if(!dev || bank>=REG(256)/8 || (op>1 && op!=4)) return 0;
    MEM(U,64)=op; MEM(U,72)=op==4?0:bank*8;
    MEM(B,80)=255;
    MEM(U,256)=BASE+64; MEM(W,264)=16; MEM(H,268)=1; MEM(H,270)=op==4?2:1;
    MEM(U,272)=BASE+DATA+offset; MEM(W,280)=4096; MEM(H,284)=op?1:3; MEM(H,286)=2;
    MEM(U,288)=BASE+80; MEM(W,296)=1; MEM(H,300)=2; MEM(H,302)=0;
    H idx=MEM(H,514);
    MEM(H,516+2*(idx%8))=0;
    fence(); MEM(H,514)=++idx; fence(); REG(80)=0;
    U start,hz,now;
    __asm__ volatile("mrs %0,cntfrq_el0":"=r"(hz));
    __asm__ volatile("mrs %0,cntvct_el0":"=r"(start));
    do {
        if(MEM(H,1026)==idx){
            fence(); REG(100)=REG(96);
            return MEM(B,80)==0;
        }
        __asm__ volatile("mrs %0,cntvct_el0":"=r"(now));
    } while(now-start<5*hz);
    // Do not reuse a DMA queue when a request may still be in flight.
    REG(112)=0;
    fence();
    MEM(U,0)=0;
    return 0;
}
U virel_u64_2_diskPut(U i,U value) {
    if(i>=CAP||value>255) return 0;
    MEM(B,DATA+i)=value;
    return 1;
}
U virel_u64_1_diskGet(U i) { return i<CAP?MEM(B,DATA+i):256; }

// Header: magic, generation, payload length, CRC32 over header and used data.
static W checksum(W end) {
    W crc=~0u;
    for(W i=0;i<end;i++){
        if(i>=12 && i<16) continue;
        crc^=MEM(B,DATA+i);
        for(int k=0;k<8;k++) crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);
    }
    return ~crc;
}
U virel_u64_2_diskSeal(U generation,U end) {
    if(end<16 || end>CAP || !generation || generation>0xfffffffful) return 0;
    MEM(W,DATA)=0x31525956;
    MEM(W,DATA+4)=generation;
    MEM(W,DATA+8)=end;
    MEM(W,DATA+12)=checksum(end);
    for(U i=end;i%4096;i++) MEM(B,DATA+i)=0;
    return 1;
}
U virel_u64_0_diskCheck(void) {
    W end=MEM(W,DATA+8);
    if(MEM(W,DATA)!=0x31525956 || end<16 || end>CAP ||
        MEM(W,DATA+12)!=checksum(end)) return 0;
    return MEM(W,DATA+4);
}
U virel_u64_0_diskBlank(void) {
    for(U i=0;i<4096;i+=8) if(MEM(U,DATA+i)) return 0;
    return 1;
}

static U transfer(U op,U bank) { return block(op,bank,0); }
// Separate graph banks at blocks [64,96) and [96,128). Publish the header last.
U virel_u64_0_graphAvailable(void) {
    U dev=MEM(U,0);
    return dev && REG(256)>=1024;
}
U virel_u64_2_graphIO(U write,U bank) {
    if(bank>1||write>1) return 0;
    U first=64+32*bank;
    if(!write && !transfer(0,first)) return 0;
    U end=MEM(W,DATA+8);
    if(end<16||end>CAP) return !write;
    for(U i=4096;i<end;i+=4096)
        if(!block(write,first+i/4096,i)) return 0;
    if(!write) return 1;
    return transfer(4,0) && transfer(1,first) && transfer(4,0);
}
U virel_u64_0_graphCRC(void) { return MEM(W,DATA+12); }
U virel_u64_2_diskIO(U op,U bank) {
    if(bank>=2) return 0;
    if(!transfer(op,bank)) return 0;
    if(!op && MEM(W,DATA+8)>4096) MEM(W,DATA+8)=0xffffffffu;
    return 1;
}
// Application partition starts at 512 KiB. Slots contain one header plus 512 blocks.
U virel_u64_2_loadApp(U handle,U index) {
    U slot=taskSlot(handle);
    if(!slot || index>=10) return 0;
    U first=128+513*index;
    if(!transfer(0,first) || MEM(W,DATA)!=0x31415056) return 0;
    MEM(U,96)=MEM(U,DATA+16);
    W length=MEM(W,DATA+4), expected=MEM(W,DATA+8);
    if(!length || length>BLOCK || length%4) return 0;
    U dest=WORD(CONTEXT(slot)+312);
    W crc=~0u;
    for(U i=0;i<length;i++) {
        if(i%4096==0 && !transfer(0,first+1+i/4096)) return 0;
        B byte=MEM(B,DATA+(i%4096));
        *(volatile B *)(dest+i)=byte;
        crc^=byte;
        for(int k=0;k<8;k++) crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);
    }
    if(~crc!=expected) return 0;
    for(U i=length;i<BLOCK;i+=4) *(volatile W *)(dest+i)=0;
    for(U i=0;i<BLOCK;i+=32) __asm__ volatile("dc cvau,%0"::"r"(dest+i):"memory");
    __asm__ volatile("dsb sy":::"memory");
    install(slot,dest);
    WORD(CONTEXT(slot)+864)=length;
    return 1;
}

// Exact comparison, not a hash. Snapshot shadow stays inside the EL1 scratch area.
#define PREVIOUS (DATA+CAP)
U virel_u64_0_rememberGraph(void) {
    U end=MEM(W,DATA+8);
    if(end<16||end>CAP) return 0;
    for(U i=0;i<end;i++) MEM(B,PREVIOUS+i)=MEM(B,DATA+i);
    return 1;
}
U virel_u64_1_sameGraph(U end) {
    if(end>CAP||end!=MEM(W,PREVIOUS+8)) return 0;
    for(U i=16;i<end;i++) if(MEM(B,DATA+i)!=MEM(B,PREVIOUS+i)) return 0;
    return 1;
}
U virel_u64_0_installation(void) { return MEM(U,96); }
U virel_u64_0_diskEnd(void) { return MEM(W,DATA+8); }
