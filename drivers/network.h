// VirtIO 1.0 Ethernet over MMIO. One TX in flight, eight posted RX
// buffers. Descriptors and packet buffers all reside in EL1 memory.
#define NET 0x45100000UL
#define AT(t,p) (*(volatile t *)(p))
#define RXQ (NET+4096)
#define TXQ (NET+8192)
#define RXBUF(n) (NET+12288+2048*(n))
#define TXBUF RXBUF(8)
#define SEEN AT(H,NET+8)
#define HDR 12
static void netPost(U queue,U id) {
    H idx=AT(H,queue+258);
    AT(H,queue+260+2*(idx%8))=id;
    fence();
    AT(H,queue+258)=idx+1;
    fence();
}
static U bindQueue(U dev,U index,U q) {
    REG(48)=index;
    if(REG(52)<8 || REG(68)) return 0;
    REG(56)=8;
    REG(128)=q; REG(132)=0;
    REG(144)=q+256; REG(148)=0;
    REG(160)=q+512; REG(164)=0;
    fence();
    REG(68)=1;
    return 1;
}
U virel_u64_1_netInit(U dev) {
    if(dev<0xa000000 || dev>=0xa004000 || dev%512) return 0;
    if(REG(0)!=0x74726976 || REG(4)!=2 || REG(8)!=1) return 0;
    clearWords(NET,32768+9216*CONTEXT_COUNT);
    REG(112)=0;
    fence();
    REG(112)=3;
    REG(20)=1;
    if(!(REG(16)&1)) return 0;
    REG(36)=1; REG(32)=1;
    REG(20)=0;
    if(!(REG(16)&32)) return 0;
    REG(36)=0; REG(32)=32; // VIRTIO_NET_F_MAC
    REG(112)=11;
    fence();
    if(!(REG(112)&8) || !bindQueue(dev,0,RXQ) || !bindQueue(dev,1,TXQ)) return 0;
    for(U i=0;i<8;i++) {
        U desc=RXQ+16*i;
        AT(U,desc)=RXBUF(i);
        AT(W,desc+8)=2048;
        AT(H,desc+12)=2;
        netPost(RXQ,i);
    }
    AT(U,TXQ)=TXBUF;
    AT(U,NET)=dev;
    fence(); REG(112)=15; fence(); REG(80)=0;
    return 1;
}
static U netPages(U task,U *pages) {
    for(U i=0;i<3;i++) {
        pages[i]=messagePage(task,i+1);
        if(!pages[i]) return 0;
    }
    return 1;
}
#define BYTEWORD(i) WORD(pages[(i)/512]+8*((i)%512))
#define BOUND AT(U,NET+16)
static U pullFrame(U dev,U *idOut) {
    if(!dev||AT(H,RXQ+514)==SEEN) return 0;
    fence();
    U used=RXQ+516+8*(SEEN%8);
    U id=AT(W,used),size=AT(W,used+4);
    if(id>=8) { REG(112)=0; AT(U,NET)=0; return 0; }
    *idOut=id;
    return size;
}
static void recycle(U dev,U id) {
    SEEN++;
    REG(100)=REG(96);
    netPost(RXQ,id);
    REG(80)=0;
}
U virel_u64_1_netReceive(U task) {
    U dev=AT(U,NET),pages[3],id=8;
    if(BOUND||!netPages(task,pages)) return 0;
    U size=pullFrame(dev,&id);
    if(id==8) return 0;
    U n=0;
    if(size>=HDR+14&&size<=HDR+1514) {
        n=size-HDR;
        for(U i=0;i<n;i++) BYTEWORD(i+1)=AT(B,RXBUF(id)+HDR+i);
        BYTEWORD(0)=n;
    }
    recycle(dev,id);
    return n;
}
static U transmit(U dev,U n) {
    for(U i=0;i<6;i++) AT(B,TXBUF+HDR+6+i)=AT(B,dev+256+i);
    AT(W,TXQ+8)=n+HDR;
    REG(100)=REG(96);
    netPost(TXQ,0);
    REG(80)=1;
    return n;
}
U virel_u64_1_netSend(U task) {
    U dev=AT(U,NET),pages[3];
    if(!dev||!netPages(task,pages)||AT(H,TXQ+258)!=AT(H,TXQ+514)) return 0;
    fence();
    U n=BYTEWORD(0);
    if(n<14 || n>1514) return 0;
    for(U i=0;i<n;i++) {
        U b=BYTEWORD(i+1);
        if(b>255) return 0;
        AT(B,TXBUF+HDR+i)=b;
    }
    return transmit(dev,n);
}
