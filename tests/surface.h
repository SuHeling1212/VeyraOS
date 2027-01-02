// Exercise real physical mappings and virtio-gpu scanout; test-only.
U virel_u64_0_surfaceSelfTest(void) {
    U base=virel_u64_0_poolUsed();
    U a=virel_u64_0_taskCreate(),b=virel_u64_0_taskCreate();
    if(!a||!b) return 0;
    U frame=virel_u64_0_frameAlloc();
    if(!frame||!virel_u64_3_frameMap(a,4,frame)) return 0;
    U existing=messagePage(a,4);
    WORD(existing)=0x123456;
    if(virel_u64_3_surfaceOpen(a,401,200)||virel_u64_3_surfaceOpen(a,320,0)) return 0;
    U first=virel_u64_3_surfaceOpen(a,320,200);
    if(first!=5||virel_u64_3_surfaceOpen(a,1,1)) return 0;
    for(U i=0;i<125;i++) {
        U p=messagePage(a,first+i);
        if(!p||messagePage(b,first+i)||WORD(p)||WORD(p+4088)) return 0;
        WORD(p)=0x102030+i;
    }
    U last=messagePage(a,first+124);
    WORD(last+4088)=0xaabbcc;
    if(!virel_u64_1_surfacePresent(a)) return 0;
    if(AT(W,PIXELS)!=0x102030||AT(W,PIXELS+4*(VIEW_W+192))!=0x102031||AT(W,PIXELS+4*(199*VIEW_W+319))!=0xaabbcc) return 0;
    WORD(last+4088)=0x1000000;
    if(virel_u64_1_surfacePresent(a)||AT(W,PIXELS+4*(199*VIEW_W+319))!=0xaabbcc) return 0;
    if(!virel_u64_1_surfaceClose(a)||!virel_u64_1_surfaceClose(a)||virel_u64_1_surfaceBase(a)||messagePage(a,first)||WORD(existing)!=0x123456) return 0;
    // A live resize can relocate without destroying an unrelated shared grant.
    if(virel_u64_3_surfaceOpen(a,8,8)!=5) return 0;
    U blocker=virel_u64_0_frameAlloc();
    if(!blocker||!virel_u64_3_frameMap(a,6,blocker)) return 0;
    WORD(messagePage(a,5))=0xabcdef;
    WORD(messagePage(a,6))=0x123abc;
    U relocated=virel_u64_3_surfaceResize(a,64,64);
    if(relocated!=7||messagePage(a,5)||WORD(messagePage(a,6))!=0x123abc||WORD(messagePage(a,7))) return 0;
    if(!virel_u64_1_frameFree(blocker)||!virel_u64_1_surfaceClose(a)) return 0;
    // Exhaust physical memory while a small surface is live. Growing must
    // roll back every staged frame, preserve the original size and pixels.
    if(virel_u64_3_surfaceOpen(a,64,64)!=5) return 0;
    WORD(messagePage(a,5))=0x112233;
    U head=0,p;
    while((p=takePage())) { WORD(p)=head;head=p; }
    for(U i=0;i<3;i++) { if(!head) return 0;p=head;head=WORD(p);dropPage(p); }
    U held=virel_u64_0_poolUsed();
    if(virel_u64_3_surfaceResize(a,320,200)||virel_u64_1_surfaceBase(a)!=5||SURFACE_W(surfaceSlot(a))!=64||SURFACE_H(surfaceSlot(a))!=64||virel_u64_0_poolUsed()!=held||WORD(messagePage(a,5))!=0x112233||WORD(existing)!=0x123456) return 0;
    if(!virel_u64_1_surfaceClose(a)) return 0;
    held=virel_u64_0_poolUsed();
    if(virel_u64_3_surfaceOpen(a,320,200)||virel_u64_1_surfaceBase(a)||virel_u64_0_poolUsed()!=held||messagePage(a,5)||WORD(existing)!=0x123456) return 0;
    while(head) { p=head;head=WORD(p);dropPage(p); }
    if(virel_u64_3_surfaceOpen(a,320,200)!=5||WORD(messagePage(a,5))) return 0;
    if(virel_u64_3_surfaceResize(a,400,256)!=5||!messagePage(a,204)) return 0;
    if(virel_u64_3_surfaceResize(a,8,8)!=5||messagePage(a,6)||WORD(messagePage(a,5))) return 0;
    if(!virel_u64_1_frameFree(frame)||!virel_u64_1_taskRelease(a)||!virel_u64_1_taskRelease(b)) return 0;
    return virel_u64_0_poolUsed()==base;
}
