// Freestanding AAPCS64, no static storage. All queue state belongs to EL1.
typedef unsigned long U;
typedef unsigned int W;
typedef unsigned short H;
typedef unsigned char B;
#define REG(x) AT(W,dev+(x))
#define fence() __asm__ volatile("dmb sy" ::: "memory")
#define AT(t,p) (*(volatile t *)(p))
#define INPUT_KEY 0x45110000UL
#define INPUT_PTR 0x45111000UL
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

static int stop(U q) {
    U dev=AT(U,q+768);
    if(!dev) return 1;
    REG(112)=0;
    fence();
    for(U i=0;i<1000000;i++) {
        if(!REG(112)) {
            fence();
            for(U j=0;j<4096;j+=8) AT(U,q+j)=0;
            return 1;
        }
    }
    return 0;
}
U vkm_init(void) {
    return !AT(U,INPUT_KEY+768) && !AT(U,INPUT_PTR+768);
}
U vkm_exit(void) {
    return stop(INPUT_KEY) & stop(INPUT_PTR);
}
static int setupPeripheral(U dev,U q) {
    AT(U,q+768)=dev;
    if(!stop(q)) return 0;
    AT(U,q+768)=dev;
    REG(112)=3;
    REG(20)=1;
    if(!(REG(16)&1)) goto fail;
    REG(36)=1; REG(32)=1;
    REG(36)=0; REG(32)=0;
    REG(112)=11;
    fence();
    if(!(REG(112)&8) || !bindQueue(dev,0,q)) goto fail;
    AT(H,q+256)=1; // polling only, suppress used interrupts
    REG(112)=15;
    fence();
    return 1;
fail:
    stop(q);
    return 0;
}
U vkm_probe(U dev) {
    if(dev<0xa000000 || dev>=0xa004000 || dev%512) return 0;
    if(REG(0)!=0x74726976 || REG(4)!=2) return 0;
    if(REG(8)!=18) return 0;
    // VIRTIO_INPUT_CFG_EV_BITS for EV_REL or EV_KEY.
    AT(H,dev+256)=0x0211; fence();
    int pointer=AT(B,dev+258)>0 && (AT(B,dev+264)&3)==3;
    if(!pointer) {
        AT(H,dev+256)=0x0111; fence();
        if(AT(B,dev+258)<4 || !(AT(B,dev+267)&64)) return 0;
    }
    U q=pointer?INPUT_PTR:INPUT_KEY;
    if(AT(U,q+768) || !setupPeripheral(dev,q)) return 0;
    for(U i=0;i<8;i++) {
        AT(U,q+16*i)=q+1024+8*i;
        AT(W,q+16*i+8)=8; AT(H,q+16*i+12)=2;
        netPost(q,i);
    }
    REG(80)=0;
    return pointer?2:1;
}
// type:16, code:16, signed value:32. Zero also denotes SYN_REPORT.
U vkm_event(U kind) {
    if(kind!=1 && kind!=2) return 0;
    U q=kind==1?INPUT_KEY:INPUT_PTR;
    U dev=AT(U,q+768);
    H seen=AT(H,q+776);
    if(!dev || AT(H,q+514)==seen) return 0;
    fence();
    U entry=q+516+8*(seen%8);
    W id=AT(W,entry);
    if(id>=8 || AT(W,entry+4)!=8) { stop(q); return 0; }
    U p=q+1024+8*id;
    U ev=((U)AT(H,p)<<48)|((U)AT(H,p+2)<<32)|AT(W,p+4);
    AT(H,q+776)=seen+1;
    netPost(q,id);
    REG(100)=REG(96); REG(80)=0;
    return ev;
}

