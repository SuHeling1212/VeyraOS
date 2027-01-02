// A single explicitly authorized EL0 graphics manager or delegated surface client may own a Venus context.
// The guest wire protocol is carried in bounded messages; CPU mappings and
// VirtIO resource IDs are managed here, never supplied as physical pointers.
#define VENUS_OWNER AT(U,GPU_CTRL+864)
#define VENUS_FENCE AT(U,GPU_CTRL+872)
#define VENUS_EXPORT_LEN AT(U,GPU_CTRL+880)
#define VENUS_EXPORT_OFFSET BLOCK
#define VENUS_REPLY_MAP 0
static void venusMapRegion(U offset,U size,int enable) {
    U first=GPU_HOSTMEM+offset,end=(first+size+BLOCK-1)&~(BLOCK-1);
    first&=~(BLOCK-1);
    for(U addr=first;addr<end;addr+=BLOCK)
        WORD(TABLES+4096+8*(addr>>21))=enable?(addr|0x401UL|NX):0;
    invalidate();
}
static int venusCreateBlob(W resource,U blob,U size) {
    U req=GPU_CTRL+1024;
    clearWords(req,3072);
    AT(W,req)=0x10c;AT(W,req+16)=1;
    AT(W,req+24)=resource;AT(W,req+28)=2;AT(W,req+32)=1;
    AT(U,req+40)=blob;AT(U,req+48)=size;
    return gpuExchange(56,0x10c);
}
U virel_u64_0_venusAvailable(void) { return AT(U,GPU_CTRL+768) && GPU_PCI_COMMON && GPU_VERSION>=0x400000 ? GPU_VERSION : 0; }
U virel_u64_1_venusOpen(U task) {
    if(!taskSlot(task)||VENUS_OWNER||!GPU_PCI_COMMON||!GPU_HOSTMEM||GPU_HOSTMEM_SIZE<2*BLOCK||GPU_VERSION<0x400000) return 0;
    if(!gpuRequest(0x200)) return 0;
    if(!venusCreateBlob(2,0,4096)) { gpuRequest(0x201);return 0; }
    venusMapRegion(0,4096,1);
    if(!gpuRegion(0x208,2,0,0,0)) { venusMapRegion(0,4096,0);gpuRequest(0x201);gpuRegion(0x102,2,0,0,0);return 0; }
    clearWords(GPU_HOSTMEM,4096);
    if(!gpuRequest(0x207)||AT(W,GPU_HOSTMEM)!=137||AT(W,GPU_HOSTMEM+4)||AT(W,GPU_HOSTMEM+8)!=1) {
        gpuRequest(0x201);venusMapRegion(0,4096,0);gpuRegion(0x209,2,0,0,0);gpuRegion(0x102,2,0,0,0);return 0;
    }
    VENUS_OWNER=task;VENUS_FENCE=1;VENUS_EXPORT_LEN=0;
    return AT(W,GPU_HOSTMEM+16);
}
U virel_u64_2_venusSubmit(U task,U words) {
    if(task!=VENUS_OWNER||!words||words>495) return 0;
    U staging=messagePage(task,1);
    if(!staging) return 0;
    U req=GPU_CTRL+1024;
    clearWords(req,3072);
    clearWords(GPU_HOSTMEM,4096);
    AT(W,req)=0x207;AT(W,req+4)=3;AT(U,req+8)=++VENUS_FENCE;AT(W,req+16)=1;
    AT(W,req+24)=4*(words+4);
    // Seek the reply stream to zero before the caller's command.
    AT(W,req+32)=179; AT(W,req+36)=0; AT(U,req+40)=0;
    for(U i=0;i<words;i++) {
        U word=WORD(staging+8*(i+1));
        if(word>0xffffffffUL) return 0;
        AT(W,req+48+4*i)=(W)word;
    }
    if(!gpuExchange(48+4*words,0x207)) return 0;
    fence();
    return 1;
}
U virel_u64_2_venusRead(U task,U index) {
    if(task!=VENUS_OWNER||index>=1024) return 0;
    return AT(W,GPU_HOSTMEM+4*index);
}
U virel_u64_1_venusExport(U task) {
    if(task!=VENUS_OWNER||VENUS_EXPORT_LEN) return 0;
    U staging=messagePage(task,1);
    if(!staging) return 0;
    U memory=WORD(staging),bytes=WORD(staging+8);
    if(!memory||!bytes||bytes>BLOCK) return 0;
    U size=(bytes+4095)&~4095UL;
    if(!venusCreateBlob(3,memory,size)) return 0;
    venusMapRegion(VENUS_EXPORT_OFFSET,size,1);
    if(!gpuRegion(0x208,3,VENUS_EXPORT_OFFSET,0,0)) {
        venusMapRegion(VENUS_EXPORT_OFFSET,size,0);gpuRegion(0x102,3,0,0,0);return 0;
    }
    VENUS_EXPORT_LEN=size;return 1;
}
U virel_u64_2_venusPixel(U task,U index) {
    if(task!=VENUS_OWNER||index>=VENUS_EXPORT_LEN/4) return 0;
    fence();return AT(W,GPU_HOSTMEM+VENUS_EXPORT_OFFSET+4*index);
}
U virel_u64_1_venusReadPixels(U task) {
    if(task!=VENUS_OWNER) return 0;
    U staging=messagePage(task,1);
    if(!staging) return 0;
    U index=WORD(staging),count=WORD(staging+8);
    if(!count || count>511 || index>VENUS_EXPORT_LEN/4 || count>VENUS_EXPORT_LEN/4-index) return 0;
    fence();
    for(U i=0;i<count;i++)
        WORD(staging+8*(i+1))=AT(W,GPU_HOSTMEM+VENUS_EXPORT_OFFSET+4*(index+i));
    return count;
}
U virel_u64_1_venusReleaseExport(U task) {
    if(task!=VENUS_OWNER) return 0;
    if(!VENUS_EXPORT_LEN) return 1;
    venusMapRegion(VENUS_EXPORT_OFFSET,VENUS_EXPORT_LEN,0);
    if(!gpuRegion(0x209,3,0,0,0)||!gpuRegion(0x102,3,0,0,0)) return 0;
    VENUS_EXPORT_LEN=0;return 1;
}
U virel_u64_1_venusClose(U task) {
    if(task!=VENUS_OWNER) return 1;
    int exportReleased=virel_u64_1_venusReleaseExport(task);
    int contextReleased=gpuRequest(0x201);
    venusMapRegion(0,4096,0);
    int replyUnmapped=gpuRegion(0x209,2,0,0,0);
    int replyReleased=replyUnmapped && gpuRegion(0x102,2,0,0,0);
    VENUS_OWNER=0;VENUS_EXPORT_LEN=0;
    if(exportReleased && contextReleased && replyReleased) return 1;
    // A timed-out host resource must never be reused by another process.
    GPU_VERSION=0;
    return 0;
}
