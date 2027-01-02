// CPU0 between scheduler batches, inside the lifecycle transaction.
// Never split a block containing a live stack, heap or DMA allocation.
// Extra blocks dedicate page zero to their own identity L3 table.
#define VK_EXTENT_OWNER 0xfffaUL
#define VK_BLOCK_CELL(i) WORD(TABLES+8192+8*((POOL-0x40000000UL)/BLOCK+(i)))
static void vkReplaceBlock(U i,U descriptor) {
    VK_BLOCK_CELL(i)=0;
    invalidate();
    VK_BLOCK_CELL(i)=descriptor;
    invalidate();
}
static U vkLeaf(U code) {
    U i=(code-POOL)/BLOCK;
    U table=i?POOL+i*BLOCK:VK_TABLE;
    return table+8*((code%BLOCK)/4096);
}
static U vkAllocateCode(U pages) {
    if(!pages || pages>VK_TEXT/4096) return 0;
    U empty=EXTENTS;
    for(U i=0;i<EXTENTS;i++) {
        if(i && EXTENT_OWNER(i)!=VK_EXTENT_OWNER) {
            if(!EXTENT_OWNER(i) && empty==EXTENTS) empty=i;
            continue;
        }
        U page=vkPageRun(&USED(i,0),pages);
        if(page<512) return POOL+i*BLOCK+page*4096;
    }
    if(empty==EXTENTS) return 0;
    U base=POOL+empty*BLOCK;
    EXTENT_OWNER(empty)=VK_EXTENT_OWNER;
    for(U w=0;w<8;w++) USED(empty,w)=0;
    USED(empty,0)=1;
    for(U j=0;j<512;j++)
        WORD(base+8*j)=(base+j*4096)|0x707UL|NX;
    vkReplaceBlock(empty,base|3);
    return base+vkPageRun(&USED(empty,0),pages)*4096;
}
static void vkFreeCode(U code,U pages) {
    U i=(code-POOL)/BLOCK;
    freeRun(code,pages);
    if(!i || USED(i,0)!=1) return;
    for(U w=1;w<8;w++) if(USED(i,w)) return;
    U base=POOL+i*BLOCK;
    vkReplaceBlock(i,base|0x705UL|NX);
    clearWords(base,4096);
    USED(i,0)=0;
    EXTENT_OWNER(i)=0;
}
