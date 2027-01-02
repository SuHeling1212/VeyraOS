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
U virel_u64_1_diskInit(U dev) {
    if(dev<0xa000000 || dev>=0xa004000 || dev%512) return 0;
    if(REG(0)!=0x74726976 || REG(4)!=2 || REG(8)!=2) return 0;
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
#define PREVIOUS (DATA+CAP)
#define FROZEN (PREVIOUS+CAP)
#define STARTED MEM(U,104)
#define STATE MEM(U,112)
#define FIRST MEM(U,120)
#define CURSOR MEM(U,128)
#define PHASE MEM(U,136)
#define UNCERTAIN MEM(U,168)
static U submit(U op,U bank,U offset) {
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
    STARTED=virel_u64_0_clockMillis();
    return 1;
}
// 1 in flight, 2 completed, 3 failed. Only one descriptor chain is active.
static U completion(void) {
    U dev=MEM(U,0);
    if(!dev) return 3;
    if(MEM(H,1026)==MEM(H,514)) {
        fence(); REG(100)=REG(96);
        return MEM(B,80)==0?2:3;
    }
    if(virel_u64_0_clockMillis()-STARTED<5000) return 1;
    // Retire the queue before its DMA memory could be reused.
    REG(112)=0;
    fence();
    MEM(U,0)=0;
    return 3;
}
static U nextWrite(void) {
    if(CURSOR<MEM(W,FROZEN+8)) {
        U off=CURSOR;
        CURSOR+=4096;
        return submit(1,FIRST+off/4096,FROZEN-DATA+off);
    }
    PHASE++;
    if(PHASE==2) return submit(1,FIRST,FROZEN-DATA);
    return submit(4,0,0);
}
U virel_u64_0_graphPoll(void) {
    if(STATE!=1) return STATE;
    U result=completion();
    if(result==1) return 1;
    if(result==3) { if(PHASE>=2) UNCERTAIN=1; STATE=3; return 3; }
    if(PHASE==3) {
        U end=MEM(W,FROZEN+8);
        for(U i=0;i<end;i++) MEM(B,PREVIOUS+i)=MEM(B,FROZEN+i);
        STATE=2;
    } else if(!nextWrite()) { if(PHASE>=2) UNCERTAIN=1; STATE=3; }
    return STATE;
}
U virel_u64_1_graphSubmit(U bank) {
    U end=MEM(W,DATA+8);
    if(STATE==1 || bank>1 || end<16 || end>CAP) return 0;
    // Capture an immutable image. DATA may subsequently hold another disk read.
    for(U i=0;i<((end+4095)&~4095UL);i+=8) MEM(U,FROZEN+i)=MEM(U,DATA+i);
    UNCERTAIN=0;
    FIRST=64+32*bank;
    PHASE=0;
    CURSOR=4096;
    STATE=nextWrite()?1:3;
    return STATE==1;
}
U virel_u64_0_graphUncertain(void) { return UNCERTAIN; }
static U block(U op,U bank,U offset) {
    // Legacy synchronous callers serialize behind a background transaction.
    while(STATE==1) virel_u64_0_graphPoll();
    if(!submit(op,bank,offset)) return 0;
    U status;
    do { status=completion(); } while(status==1);
    return status==2;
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
    if(!transfer(4,0)) return 0;
#ifdef TEST_GRAPH_DELETE
    if(MEM(U,160)==1) { MEM(U,160)=0; return 0; }
#endif
    // From the header write onward, a failed device completion is ambiguous.
    if(!transfer(1,first)) return 2;
#ifdef TEST_GRAPH_DELETE
    if(MEM(U,160)==2) { MEM(U,160)=0; return 2; }
#endif
    return transfer(4,0)?1:2;
}
#ifdef TEST_GRAPH_DELETE
U virel_u64_1_graphFaultOnce(U stage) {
    if(stage<1||stage>2) return 0;
    MEM(U,160)=stage;return 1;
}
#endif
// Reserved blocks 4..63: redundant application-definition catalog, separate
// from Store (0..1), root descriptors (2..3), graph (64..127) and code slots.
#define CATALOG_BLOCKS 30UL
#define CATALOG_CAP (CATALOG_BLOCKS*4096)
U virel_u64_0_catalogAvailable(void) { return virel_u64_0_graphAvailable(); }
U virel_u64_2_catalogIO(U write,U bank) {
    if(bank>1||write>1||!virel_u64_0_catalogAvailable()) return 0;
    U first=4+bank*CATALOG_BLOCKS;
    if(!write) {
        if(!transfer(0,first)) return 0;
        U end=MEM(W,DATA+8);
        if(end>CATALOG_CAP) { MEM(W,DATA+8)=0xffffffffu; return 1; }
        for(U i=4096;i<end;i+=4096) if(!block(0,first+i/4096,i)) return 0;
        return 1;
    }
    U end=MEM(W,DATA+8);
    if(end<16||end>CATALOG_CAP||!virel_u64_0_diskCheck()) return 0;
    for(U i=4096;i<end;i+=4096) if(!block(1,first+i/4096,i)) return 0;
    // Publish on disk only after every payload block is durable.
    if(!transfer(4,0)) return 0;
    if(!transfer(1,first)) return 2;
    return transfer(4,0)?1:2;
}
U virel_u64_0_graphCRC(void) { return MEM(W,DATA+12); }
U virel_u64_2_diskIO(U op,U bank) {
    // Blocks 2 and 3 hold redundant root descriptors on full-size disks.
    if(bank>=4 || (bank>=2 && !virel_u64_0_graphAvailable())) return 0;
    if(!transfer(op,bank)) return 0;
    if(!op && MEM(W,DATA+8)>4096) MEM(W,DATA+8)=0xffffffffu;
    return 1;
}
// Application partition starts at 512 KiB. Slots contain one header plus
// 512 blocks. The VPA1 magic defines the AArch64 flat EL0 ABI.
static U appHeader(U index,U installation) {
    if(index>65535) return 0;
    U first=128+513*index;
    if(!transfer(0,first)||MEM(W,DATA)!=0x31415056) return 0;
    U length=MEM(W,DATA+4),actual=MEM(U,DATA+16);
    if(!length||length>BLOCK||length%4||!actual||(installation&&actual!=installation)) return 0;
    return length;
}
// A new application may be uploaded only into a vacant, already provisioned
// slot. The header remains zero until all bytes have been written and flushed.
U virel_u64_2_appUploadReady(U index,U length) {
    U dev=MEM(U,0);
    if(!dev||index>65535||!length||length>BLOCK||length%4) return 0;
    U first=128+513*index,blocks=(length+4095)/4096;
    if(first+1+blocks>REG(256)/8 || !transfer(0,first)) return 0;
    for(U i=0;i<4096;i++) if(MEM(B,DATA+i)) return 0;
    return 1;
}
// Find a vacant backing slot by capacity rather than exposing its number to EL0.
U virel_u64_2_appVacantFrom(U start,U length) {
    U dev=MEM(U,0);
    if(!dev||start>65535||!length||length>BLOCK||length%4) return 0;
    U blocks=(length+4095)/4096,capacity=REG(256)/8;
    for(U index=start;index<=65535;index++) {
        U first=128+513*index;
        if(first+1+blocks>capacity) return 0;
        if(!transfer(0,first)) return 0;
        if(virel_u64_0_diskBlank()) return index+1;
    }
    return 0;
}
U virel_u64_4_appUploadWrite(U context,U index,U offset,U count) {
    if(index>65535||offset>=BLOCK||count==0||count>511||count>BLOCK-offset) return 0;
    // Validate all application bytes before using the disk scratch.
    for(U i=0;i<count;i++) if(virel_u64_2_messageRead(context,i+1)>255) return 0;
    U first=129+513*index;
    for(U done=0;done<count;) {
        U at=offset+done,within=at%4096,n=4096-within;
        if(n>count-done) n=count-done;
        if(!transfer(0,first+at/4096)) return 0;
        for(U j=0;j<n;j++) MEM(B,DATA+within+j)=virel_u64_2_messageRead(context,1+done+j);
        if(!transfer(1,first+at/4096)) return 0;
        done+=n;
    }
    return 1;
}
U virel_u64_3_appUploadCommit(U index,U length,U installation) {
    if(!installation||!virel_u64_2_appUploadReady(index,length)) return 0;
    U first=128+513*index;
    W crc=~0u;
    for(U offset=0;offset<length;offset+=4096) {
        if(!transfer(0,first+1+offset/4096)) return 0;
        for(U j=0;j<4096 && offset+j<length;j++) {
            crc^=MEM(B,DATA+j);
            for(int k=0;k<8;k++) crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);
        }
    }
    if(!transfer(4,0)) return 0;
    for(U j=0;j<4096;j+=8) MEM(U,DATA+j)=0;
    MEM(W,DATA)=0x31415056; MEM(W,DATA+4)=length; MEM(W,DATA+8)=~crc;
    MEM(U,DATA+16)=installation;
    return transfer(1,first) && transfer(4,0);
}
// Read immutable installation bytes in one disk-block window. Never expose
// the native scratch address; the kernel binary object's ACL controls reads.
U virel_u64_2_appImageValid(U index,U installation) {
    U length=appHeader(index,installation);
    if(!length) return 0;
    W expected=MEM(W,DATA+8),crc=~0u;
    U first=129+513*index;
    for(U offset=0;offset<length;offset+=4096) {
        if(!transfer(0,first+offset/4096)) return 0;
        for(U j=0;j<4096 && offset+j<length;j++) {
            crc^=MEM(B,DATA+j);
            for(int k=0;k<8;k++) crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);
        }
    }
    return (~crc)==expected;
}
U virel_u64_2_appImageSize(U index,U installation) { return appHeader(index,installation); }
#define IMAGE_READ_OFFSET MEM(U,144)
#define IMAGE_READ_COUNT MEM(U,152)
U virel_u64_3_appImageRead(U index,U installation,U offset) {
    IMAGE_READ_COUNT=0;
    U length=appHeader(index,installation);
    if(!length||offset>=length||!transfer(0,129+513*index+offset/4096)) return 0;
    IMAGE_READ_OFFSET=offset%4096;
    U count=4096-IMAGE_READ_OFFSET;
    if(count>length-offset) count=length-offset;
    IMAGE_READ_COUNT=count;
    return count;
}
U virel_u64_1_appImageByte(U i) {
    return i<IMAGE_READ_COUNT?MEM(B,DATA+IMAGE_READ_OFFSET+i):256;
}
U virel_u64_3_loadAppChecked(U handle,U index,U installation) {
    U slot=taskSlot(handle);
    if(!slot) return 0;
    U length=appHeader(index,installation);
    if(!length) return 0;
    U first=128+513*index;
    MEM(U,96)=MEM(U,DATA+16);
    W expected=MEM(W,DATA+8);
    // Only reuse a live image after comparing all bytes. Never trust CRC
    // or a disk-supplied installation ID as evidence of code equality.
    U candidate=0;
    EACH(s)
        if(WORD(CONTEXT(s)+864)==length && WORD(CONTEXT(s)+920)==index) {
            candidate=WORD(SLOT(s)); break;
        }
    U table=candidate?candidate:takePage();
    if(!table) return 0;
    W crc=~0u;
    for(U offset=0;offset<length;offset+=4096) {
        if(!transfer(0,first+1+offset/4096)) goto failed;
        U n=offset/4096;
        U dest=candidate?PHYS(LEAF(table,n)):takePage();
        if(!dest) goto failed;
        if(!candidate) LEAF(table,n)=dest|CODE_PTE;
        for(U j=0;j<4096 && offset+j<length;j++) {
            B byte=MEM(B,DATA+j);
            if(candidate) {
                if(*(volatile B *)(dest+j)!=byte) goto failed;
            } else *(volatile B *)(dest+j)=byte;
            crc^=byte;
            for(int k=0;k<8;k++) crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);
        }
        if(!candidate) for(U j=0;j<4096;j+=32)
            __asm__ volatile("dc cvau,%0"::"r"(dest+j):"memory");
    }
    if(~crc!=expected) goto failed;
    WORD(SLOT(slot))=table|3;
    invalidate();
    __asm__ volatile("ic iallu; dsb sy; isb":::"memory");
    WORD(CONTEXT(slot)+920)=index;
    WORD(CONTEXT(slot)+864)=length;
    return 1;
failed:
    if(!candidate) releaseTable(table);
    return 0;
}

// Preserve the old unpinned boot-slot ABI for compatible kernel builds.
U virel_u64_2_loadApp(U handle,U index) { return virel_u64_3_loadAppChecked(handle,index,0); }

// Exact comparison, not a hash. Snapshot shadow stays inside the EL1 scratch area.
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
