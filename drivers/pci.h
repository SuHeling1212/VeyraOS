// Read-only discovery on the FDT-validated 16 MiB low ECAM window.
// Only follow configured bridges, never assign bus numbers while probing.
static U pciFind(U ecam,W id,W classMask,W classValue) {
    W todo=1,done=0;
    while(todo) {
        U bus=0;
        while(!(todo&(1U<<bus))) bus++;
        done|=1U<<bus;
        todo&=~done;
        for(U slot=0;slot<32;slot++) {
            U first=ecam+(bus<<20)+(slot<<15);
            if(AT(H,first)==0xffff) continue;
            U count=(AT(B,first+14)&128)?8:1;
            for(U fn=0;fn<count;fn++) {
                U p=first+(fn<<12);
                W device=AT(W,p);
                if((device&65535)==65535) continue;
                W cls=AT(W,p+8)>>8;
                if(device==id && (cls&classMask)==classValue &&
                   !(AT(B,p+14)&127)) return p;
                if((cls>>8)==0x0604 && (AT(B,p+14)&127)==1) {
                    W secondary=AT(B,p+25),last=AT(B,p+26);
                    if(secondary>bus && secondary<=last && secondary<16)
                        todo|=(1U<<secondary)&~done;
                }
            }
        }
    }
    return 0;
}
// Return a validated capability offset. Programming requires an IRQ domain.
static U pciInterruptCap(U p,B kind) {
    if((kind!=5 && kind!=17) || !(AT(H,p+6)&16)) return 0;
    U visited=0;
    for(U off=AT(B,p+52);off;) {
        if(off<64 || off%4 || (visited&(1UL<<(off/4)))) return 0;
        visited|=1UL<<(off/4);
        if(AT(B,p+off)==kind) {
            H flags=AT(H,p+off+2);
            U size=kind==17?12:((flags&128)?14:10);
            if(kind==5 && (flags&256)) size+=10;
            return off+size<=256?off:0;
        }
        off=AT(B,p+off+1);
    }
    return 0;
}
static int pciBarRange(U start,U size,U offset,U length) {
    return start && size && length && start+size>start &&
           offset<size && length<=size-offset;
}
