// The first pool extent has a shared L3 identity table. Allocate from its
// high end so the regular low-first page allocator can use every other page.
// CPU0 only, under the lifecycle gate between scheduler batches.
static U vkPageRun(volatile U *bits,U pages) {
    if(!pages || pages>512) return 512;
    U run=0;
    for(U i=512;i;) {
        --i;
        if(bits[i/64]&(1UL<<(i%64))) { run=0; continue; }
        if(++run==pages) {
            for(U k=i;k<i+pages;k++) bits[k/64]|=1UL<<(k%64);
            return i;
        }
    }
    return 512;
}
static U vkLayout(U count,const volatile U *sizes,volatile U *offsets) {
    if(!count || count>VK_MAX) return 0;
    U cursor=16,code=0;
    for(U i=0;i<count;i++) {
        U size=sizes[i];
        if(size<=112 || size>VK_TEXT+256) return 0;
        offsets[i]=cursor*4096;
        cursor+=(size+4095)/4096;
        code+=(size-112+4095)/4096;
        if(cursor+code>512) return 0;
    }
    return cursor;
}
