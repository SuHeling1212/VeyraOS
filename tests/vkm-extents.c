// Host model of physical memory and TLB notifications, real allocator logic.
#include <assert.h>
#include <string.h>
typedef unsigned long U;
#define EXTENTS 4UL
#define BLOCK 0x200000UL
#define POOL 0x45600000UL
#define TABLES 0x45000000UL
#define VK_TABLE (POOL+8192)
#define VK_TEXT 262144UL
#define VK_MAX 63UL
#define NX (3UL<<53)
static U mem[(POOL-TABLES+EXTENTS*BLOCK)/8],owners[4],bits[4][8],flushes;
#define WORD(addr) mem[((addr)-TABLES)/8]
#define EXTENT_OWNER(i) owners[i]
#define USED(i,w) bits[i][w]
static void invalidate(void) { flushes++; }
static void clearWords(U base,U bytes) { memset(&WORD(base),0,bytes); }
static void freeRun(U base,U pages) {
    U i=(base-POOL)/BLOCK,p=(base%BLOCK)/4096;
    while(pages--) {
        assert(bits[i][p/64]&(1UL<<(p%64)));
        bits[i][p/64]&=~(1UL<<(p%64));
        p++;
    }
}
#include "../modules/pages.h"
#include "../modules/extents.h"
int main(void) {
    U size=272,off;
    assert(vkLayout(1,&size,&off)==17);
    owners[0]=0xffff;
    owners[1]=0xfffd;
    memset(bits[0],255,sizeof bits[0]);
    assert(!vkAllocateCode(0) && !vkAllocateCode(65));
    U runs[14];
    for(U j=0;j<14;j++) {
        U base=POOL+(2+j/7)*BLOCK;
        runs[j]=vkAllocateCode(64);
        assert(runs[j]==base+BLOCK-64*4096*(1+j%7));
        assert(VK_BLOCK_CELL(2+j/7)==(base|3));
        assert(WORD(vkLeaf(runs[j]))==(runs[j]|NX|0x707));
    }
    assert(!vkAllocateCode(64) && flushes==4);
    vkFreeCode(runs[2],64);
    assert(vkAllocateCode(64)==runs[2]);
    for(U j=14;j;j--) vkFreeCode(runs[j-1],64);
    for(U i=2;i<4;i++) {
        U base=POOL+i*BLOCK;
        assert(!owners[i] && VK_BLOCK_CELL(i)==(base|0x705|NX));
        for(U k=0;k<512;k++) assert(!WORD(base+8*k));
        for(U w=0;w<8;w++) assert(!bits[i][w]);
    }
    assert(owners[1]==0xfffd && flushes==8);
    bits[0][7]=0;
    U first=vkAllocateCode(64);
    assert(first==POOL+448*4096 && vkLeaf(first)==VK_TABLE+448*8);
    vkFreeCode(first,64);
    assert(owners[0]==0xffff && flushes==8);
}
