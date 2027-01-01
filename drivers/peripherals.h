// Optional QEMU virtio-mmio input and 2D scanout, EL1 only.
// Scratch lies in the existing EL1 device mapping after Ethernet and before FDT.
#define INPUT_KEY 0x45110000UL
#define INPUT_PTR 0x45111000UL
#define GPU_CTRL 0x45112000UL
#define PIXELS 0x45120000UL
#define VIEW_W SURFACE_MAX_W
#define VIEW_H SURFACE_MAX_H
_Static_assert(PIXELS+VIEW_W*VIEW_H*4<0x45200000UL,"scanout overlaps FDT");

static int setupPeripheral(U dev,U queue) {
    clearWords(queue,4096);
    REG(112)=0;
    fence();
    REG(112)=3;
    REG(20)=1;
    if(!(REG(16)&1)) return 0;
    REG(36)=1; REG(32)=1;
    REG(36)=0; REG(32)=0;
    REG(112)=11;
    fence();
    if(!(REG(112)&8) || !bindQueue(dev,0,queue)) return 0;
    AT(U,queue+768)=dev;
    REG(112)=15;
    fence();
    return 1;
}

static void gpuRect(U ptr) {
    AT(W,ptr+8)=VIEW_W; AT(W,ptr+12)=VIEW_H;
}
static int gpuRequest(U op) {
    U dev=AT(U,GPU_CTRL+768);
    U req=GPU_CTRL+1024,reply=req+128;
    if(!dev) return 0;
    clearWords(req,192);
    AT(W,req)=op;
    W size=0;
    if(op==0x101) { // RESOURCE_CREATE_2D, B8G8R8X8
        AT(W,req+24)=1; AT(W,req+28)=2;
        AT(W,req+32)=VIEW_W; AT(W,req+36)=VIEW_H;
        size=40;
    } else if(op==0x106) { // RESOURCE_ATTACH_BACKING
        AT(W,req+24)=1; AT(W,req+28)=1;
        AT(U,req+32)=PIXELS; AT(W,req+40)=VIEW_W*VIEW_H*4;
        size=48;
    } else {
        gpuRect(req+24);
        if(op==0x103) { AT(W,req+44)=1; size=48; }
        else if(op==0x105) { AT(W,req+48)=1; size=56; }
        else { AT(W,req+40)=1; size=48; }
    }
    AT(U,GPU_CTRL)=req; AT(W,GPU_CTRL+8)=size;
    AT(H,GPU_CTRL+12)=1; AT(H,GPU_CTRL+14)=1;
    AT(U,GPU_CTRL+16)=reply; AT(W,GPU_CTRL+24)=64; AT(H,GPU_CTRL+28)=2;
    netPost(GPU_CTRL,0);
    REG(80)=0;
    U start=virel_u64_0_clockMillis();
    while(AT(H,GPU_CTRL+514)!=AT(H,GPU_CTRL+258)) {
        if(virel_u64_0_clockMillis()-start>500) {
            REG(112)=0; AT(U,GPU_CTRL+768)=0; return 0;
        }
    }
    fence();
    REG(100)=REG(96);
    return AT(W,reply)==0x1100;
}
U virel_u64_0_presentView(void) {
    return gpuRequest(0x105) && gpuRequest(0x104);
}
// Called only at a kernel quiescence point. Check every user pixel before
// changing the scanout; never consume an arbitrary EL0 pointer.
U virel_u64_1_surfacePresent(U task) {
    U s=surfaceSlot(task);
    if(!s||!AT(U,GPU_CTRL+768)||!SURFACE_COUNT(s)) return 0;
    U w=SURFACE_W(s),h=SURFACE_H(s),first=SURFACE_BASE(s);
    if(!w||w>VIEW_W||!h||h>VIEW_H||first<4||first+SURFACE_COUNT(s)>257||SURFACE_COUNT(s)!=(w*h+511)/512) return 0;
    for(U offset=0;offset<w*h;) {
        U page=messagePage(task,first+offset/512);
        if(!page) return 0;
        for(U n=0;n<512&&offset<w*h;n++,offset++)
            if(WORD(page+8*n)>0xffffff) return 0;
    }
    clearWords(PIXELS,VIEW_W*VIEW_H*4);
    for(U offset=0;offset<w*h;) {
        U page=messagePage(task,first+offset/512);
        for(U n=0;n<512&&offset<w*h;n++,offset++)
            AT(W,PIXELS+4*((offset/w)*VIEW_W+offset%w))=(W)WORD(page+8*n);
    }
    return virel_u64_0_presentView();
}

U virel_u64_5_paintRect(U x,U y,U w,U h,U color) {
    if(x>=VIEW_W || y>=VIEW_H || w>VIEW_W-x || h>VIEW_H-y || color>0xffffff) return 0;
    for(U row=y;row<y+h;row++)
        for(U col=x;col<x+w;col++) AT(W,PIXELS+4*(row*VIEW_W+col))=color;
    return 1;
}
U virel_u64_1_peripheralInit(U dev) {
    if(dev<0xa000000 || dev>=0xa004000 || dev%512) return 0;
    if(REG(0)!=0x74726976 || REG(4)!=2) return 0;
    if(REG(8)==16) {
        if(AT(U,GPU_CTRL+768) || !setupPeripheral(dev,GPU_CTRL)) return 0;
        clearWords(PIXELS,VIEW_W*VIEW_H*4);
        if(!gpuRequest(0x101) || !gpuRequest(0x106) || !gpuRequest(0x103) ||
           !virel_u64_0_presentView()) return 0;
        return 3;
    }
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
U virel_u64_1_inputEvent(U kind) {
    if(kind!=1 && kind!=2) return 0;
    U q=kind==1?INPUT_KEY:INPUT_PTR;
    U dev=AT(U,q+768);
    H seen=AT(H,q+776);
    if(!dev || AT(H,q+514)==seen) return 0;
    fence();
    U entry=q+516+8*(seen%8);
    W id=AT(W,entry);
    if(id>=8 || AT(W,entry+4)!=8) { REG(112)=0; AT(U,q+768)=0; return 0; }
    U p=q+1024+8*id;
    U ev=((U)AT(H,p)<<48)|((U)AT(H,p+2)<<32)|AT(W,p+4);
    AT(H,q+776)=seen+1;
    netPost(q,id);
    REG(100)=REG(96); REG(80)=0;
    return ev;
}

// Caller supplies a five-bit row mask per line, least significant row first.
U virel_u64_5_paintGlyph(U x,U y,U mask,U scale,U color) {
    if(!scale || scale>2 || x>VIEW_W-5*scale || y>VIEW_H-7*scale || color>0xffffff) return 0;
    for(U row=0;row<7;row++,mask>>=5)
        for(U col=0;col<5;col++)
            if(mask&(16UL>>col))
                for(U j=0;j<scale;j++)
                    for(U k=0;k<scale;k++)
                        AT(W,PIXELS+4*((y+row*scale+j)*VIEW_W+x+col*scale+k))=color;
    return 1;
}

// Copy a validated rectangle from a client surface into an authorized
// compositor's private surface. No physical mappings or pointers are shared.
U virel_u64_8_surfaceBlit(U dest,U source,U dx,U dy,U sx,U sy,U width,U height) {
    U d=surfaceSlot(dest),s=surfaceSlot(source);
    if(!d||!s||d==s||!SURFACE_COUNT(d)||!SURFACE_COUNT(s)||!width||!height) return 0;
    U dw=SURFACE_W(d),dh=SURFACE_H(d),sw=SURFACE_W(s),sh=SURFACE_H(s);
    if(dx>=dw||dy>=dh||sx>=sw||sy>=sh||width>dw-dx||height>dh-dy||width>sw-sx||height>sh-sy) return 0;
    // Entire rectangle is checked first, so an invalid last pixel cannot
    // leave a partially mutated destination.
    for(U y=0;y<height;y++) for(U x=0;x<width;x++) {
        U from=(sy+y)*sw+sx+x,to=(dy+y)*dw+dx+x;
        U fp=messagePage(source,SURFACE_BASE(s)+from/512),tp=messagePage(dest,SURFACE_BASE(d)+to/512);
        if(!fp||!tp||WORD(fp+8*(from%512))>0xffffff) return 0;
    }
    for(U y=0;y<height;y++) for(U x=0;x<width;x++) {
        U from=(sy+y)*sw+sx+x,to=(dy+y)*dw+dx+x;
        U fp=messagePage(source,SURFACE_BASE(s)+from/512),tp=messagePage(dest,SURFACE_BASE(d)+to/512);
        WORD(tp+8*(to%512))=WORD(fp+8*(from%512));
    }
    return 1;
}
