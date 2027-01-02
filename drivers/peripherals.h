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
    REG(20)=0;
    W bits=0;
    // Require VIRGL, RESOURCE_BLOB and CONTEXT_INIT together. Never
    // negotiate graphics features on the input queues.
    if(queue==GPU_CTRL && (REG(16)&25)==25) bits=25;
    REG(36)=0; REG(32)=bits;
    AT(W,queue+784)=bits;
    REG(112)=11;
    fence();
    if(!(REG(112)&8) || !bindQueue(dev,0,queue)) return 0;
    AT(U,queue+768)=dev;
    REG(112)=15;
    fence();
    return 1;
}

#include "pci_gpu.h"

static int gpuExchange(W size,U op) {
    U dev=AT(U,GPU_CTRL+768),req=GPU_CTRL+1024,reply=GPU_CTRL+3072;
    if(!dev||size>2048||size<24) return 0;
    AT(U,GPU_CTRL)=req; AT(W,GPU_CTRL+8)=size;
    AT(H,GPU_CTRL+12)=1; AT(H,GPU_CTRL+14)=1;
    AT(U,GPU_CTRL+16)=reply; AT(W,GPU_CTRL+24)=64; AT(H,GPU_CTRL+28)=2;
    netPost(GPU_CTRL,0);
    gpuNotify(dev);
    U start=virel_u64_0_clockMillis();
    while(AT(H,GPU_CTRL+514)!=AT(H,GPU_CTRL+258)) {
        if(op==0x209) virel_u64_2_waitIRQ(62500,0);
        if(virel_u64_0_clockMillis()-start>5000) {
            gpuReset(dev); return 0;
        }
    }
    fence();
    gpuAck(dev);
    if(op==0x208) return AT(W,reply)==0x1106;
    if(op==0x108) return AT(W,reply)==0x1102 && AT(W,reply+24)==4 && AT(W,reply+32)>0;
    if(op==0x207 && (!(AT(W,reply+4)&1) || AT(U,reply+8)!=AT(U,req+8))) return 0;
    return AT(W,reply)==0x1100;
}
static int gpuRegion(U op,U x,U y,U width,U height) {
    U dev=AT(U,GPU_CTRL+768);
    U req=GPU_CTRL+1024,reply=GPU_CTRL+3072;
    if(!dev) return 0;
    clearWords(req,3072);
    AT(W,req)=op;
    W size=0;
    if(op==0x10c) { // HOST3D, MAPPABLE, blob_id 0: Venus reply SHM
        AT(W,req+16)=1;
        AT(W,req+24)=2;
        AT(W,req+28)=2;
        AT(W,req+32)=1;
        AT(U,req+48)=4096;
        size=56;
    } else if(op==0x208) {
        AT(W,req+24)=x?x:2;
        AT(U,req+32)=y;
        size=40;
    } else if(op==0x209) {
        AT(W,req+24)=x?x:2;
        size=32;
    } else if(op==0x102) {
        AT(W,req+24)=x?x:2;
        size=32;
    } else if(op==0x207) {
        // Venus wire types from virglrenderer 1.1.0 venus-protocol.
        // Configure a reply stream, then request vkEnumerateInstanceVersion.
        // Only an actual mapped and validated reply can establish API support.
        AT(W,req+4)=3; AT(U,req+8)=1; AT(W,req+16)=1;
        AT(W,req+24)=52;
        AT(W,req+32)=178; AT(U,req+40)=1;
        AT(W,req+48)=2; AT(W,req+60)=4096;
        AT(W,req+68)=137; AT(W,req+72)=1; AT(W,req+76)=1;
        size=84;
    } else if(op==0x108) { // GET_CAPSET_INFO
        AT(W,req+24)=x;
        size=32;
    } else if(op==0x200 || op==0x201) {
        AT(W,req+16)=1; // private probe context
        if(op==0x200) {
            AT(W,req+24)=3;
            AT(W,req+28)=4; // VIRTIO_GPU_CAPSET_VENUS
            AT(W,req+32)=0x6b7656;
            size=96;
        } else size=24;
    } else if(op==0x101) { // RESOURCE_CREATE_2D, B8G8R8X8
        AT(W,req+24)=1; AT(W,req+28)=2;
        AT(W,req+32)=VIEW_W; AT(W,req+36)=VIEW_H;
        size=40;
    } else if(op==0x106) { // RESOURCE_ATTACH_BACKING
        AT(W,req+24)=1; AT(W,req+28)=1;
        AT(U,req+32)=PIXELS; AT(W,req+40)=VIEW_W*VIEW_H*4;
        size=48;
    } else {
        AT(W,req+24)=x; AT(W,req+28)=y;
        AT(W,req+32)=width; AT(W,req+36)=height;
        if(op==0x103) { AT(W,req+44)=1; size=48; }
        else if(op==0x105) { AT(U,req+40)=4*(y*VIEW_W+x); AT(W,req+48)=1; size=56; }
        else { AT(W,req+40)=1; size=48; }
    }
    return gpuExchange(size,op);
}
static int gpuRequest(U op) { return gpuRegion(op,0,0,VIEW_W,VIEW_H); }
// Diagnostic only. Successful context lifetime does not imply a Vulkan ICD.
U virel_u64_0_probeVenus(void) {
    U dev=AT(U,GPU_CTRL+768);
    if(!dev || AT(W,GPU_CTRL+784)!=25) return 0;
    W count=gpuCapsetCount(dev);
    if(count>64) return 0;
    for(W i=0;i<count;i++) {
        if(!gpuRegion(0x108,i,0,0,0)) continue;
        if(!gpuRequest(0x200)) return 1;
        int blob=gpuRequest(0x10c);
        int mapped=blob && GPU_HOSTMEM && gpuRequest(0x208);
        if(mapped) { clearWords(GPU_HOSTMEM,4096); AT(W,GPU_HOSTMEM)=0xfeedcafeU; fence(); }
        int submitted=blob && gpuRequest(0x207);
        if(mapped && submitted) {
            fence();
            // Reply fields are inspected by the calling probe. No successful
            // response is inferred from the fence alone.
            GPU_VERSION=AT(W,GPU_HOSTMEM+16);
            AT(W,GPU_CTRL+844)=AT(W,GPU_HOSTMEM);
            AT(W,GPU_CTRL+848)=AT(W,GPU_HOSTMEM+4);
            AT(W,GPU_CTRL+852)=AT(W,GPU_HOSTMEM+8);
            AT(W,GPU_CTRL+856)=AT(W,GPU_HOSTMEM+12);
        }
        // End the Venus stream/context before dropping its host-visible resource.
        int contextReleased=gpuRequest(0x201);
        if(mapped) {
            // No guest mapping of the blob may survive UNMAP. Drop the
            // entire host-visible region (not the control/notify BARs) and
            // invalidate before the device's asynchronous memory teardown.
            for(U addr=GPU_HOSTMEM;addr<GPU_HOSTMEM+GPU_HOSTMEM_SIZE;addr+=BLOCK)
                WORD(TABLES+4096+8*(addr>>21))=0;
            invalidate();
        }
        int unmapped=!mapped || gpuRequest(0x209);
        AT(W,GPU_CTRL+860)=mapped+2*submitted+4*unmapped+8*contextReleased;
        int released=!blob || (unmapped && gpuRequest(0x102));
        if(!contextReleased || !released) { GPU_VERSION=0; return 2; }
        if(!blob) return 3;
        if(mapped && submitted && AT(W,GPU_CTRL+844)==137 && AT(W,GPU_CTRL+848)==0 && AT(W,GPU_CTRL+852)==1 && GPU_VERSION>=0x400000) return 6;
        GPU_VERSION=0; return submitted?5:4;
    }
    return 0;
}
U virel_u64_1_venusReplyWord(U word) {
    if(word==5) return AT(W,GPU_CTRL+860);
    if(word==6) return GPU_HOSTMEM;
    if(word==7) return GPU_HOSTMEM_SIZE;
    if(word<5) {
        if(word==3) return GPU_VERSION;
        if(word==4) return AT(W,GPU_CTRL+856);
        return AT(W,GPU_CTRL+844+word*4);
    }
    return 0;
}
U virel_u64_1_pciGPUInit(U ecam) {
    if(AT(U,GPU_CTRL+768)||!pciGpuTransport(ecam)) return 0;
    clearWords(PIXELS,VIEW_W*VIEW_H*4);
    if(!gpuRequest(0x101) || !gpuRequest(0x106) || !gpuRequest(0x103) ||
       !gpuRequest(0x105) || !gpuRequest(0x104)) return 0;
    return 1;
}
#include "venus_session.h"
U virel_u64_0_scanoutAvailable(void) { return AT(U,GPU_CTRL+768)!=0; }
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
    // The scanout backing also serves as the previous frame. Include
    // uncovered borders when switching to a smaller client. No guest can
    // supply a destination offset or read back another client's pixels.
    U left=VIEW_W,top=VIEW_H,right=0,bottom=0,page=0;
    for(U row=0;row<VIEW_H;row++) {
        for(U col=0;col<VIEW_W;col++) {
            W rgb=0;
            if(row<h && col<w) {
                U i=row*w+col;
                if(!(i%512)) page=messagePage(task,first+i/512);
                rgb=(W)WORD(page+8*(i%512));
            }
            U address=PIXELS+4*(row*VIEW_W+col);
            if(AT(W,address)==rgb) continue;
            AT(W,address)=rgb;
            if(col<left) left=col;
            if(row<top) top=row;
            if(col>=right) right=col+1;
            bottom=row+1;
        }
    }
    if(!right) return 1;
    if(gpuRegion(0x105,left,top,right-left,bottom-top) &&
       gpuRegion(0x104,left,top,right-left,bottom-top)) return 1;
    // Never treat a failed transfer as an already presented frame.
    AT(U,GPU_CTRL+768)=0;
    return 0;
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
