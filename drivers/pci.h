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

// Half-open MMIO reservations. Firmware-owned apertures can be inserted
// before fitting a new device. Never move a live mapping to make room.
typedef struct { U base,bytes,owner; } PciRange;
typedef struct { U lo,hi,count; PciRange ranges[32]; } PciWindow;
static int pciReserve(PciWindow *w,U owner,U base,U bytes) {
    if(!owner || !bytes || w->count>=32 || base<w->lo || base>=w->hi ||
       bytes>w->hi-base) return 0;
    for(U i=0;i<w->count;i++) {
        PciRange *r=w->ranges+i;
        if(base<r->base+r->bytes && r->base<base+bytes) return 0;
    }
    PciRange *r=w->ranges+w->count++;
    r->base=base; r->bytes=bytes; r->owner=owner;
    return 1;
}
static U pciAllocate(PciWindow *w,U owner,U bytes) {
    if(!w->lo || !bytes || (bytes&(bytes-1))) return 0;
    U cursor=w->lo;
    while(cursor<w->hi && bytes<=w->hi-cursor) {
        U base=(cursor+bytes-1)&~(bytes-1);
        if(base>=w->hi || bytes>w->hi-base) break;
        U next=0;
        for(U i=0;i<w->count;i++) {
            PciRange *r=w->ranges+i;
            if(base<r->base+r->bytes && r->base<base+bytes) {
                next=r->base+r->bytes;
                break;
            }
        }
        if(!next) return pciReserve(w,owner,base,bytes)?base:0;
        cursor=next;
    }
    return 0;
}
typedef struct { U pci; H command; W saved[6]; U bar[6],size[6]; } PciBars;
static void pciRestore(PciBars *d) {
    AT(H,d->pci+4)=0;
    for(U i=0;i<6;i++) AT(W,d->pci+16+4*i)=d->saved[i];
    AT(H,d->pci+4)=d->command;
}
// Call only for a quiescent type-zero endpoint. Probe with decode disabled,
// restore each pair immediately and commit only after all BARs fit.
static int pciAssign(PciWindow *w,PciBars *d,U pci) {
    if(!pci || (AT(B,pci+14)&127) || (AT(H,pci+4)&4)) return 0;
    U mark=w->count;
    d->pci=pci; d->command=AT(H,pci+4);
    for(U i=0;i<6;i++) {
        d->saved[i]=AT(W,pci+16+4*i);
        d->bar[i]=d->size[i]=0;
    }
    AT(H,pci+4)=0;
    for(U i=0;i<6;i++) {
        U reg=pci+16+4*i;
        W value=d->saved[i];
        if(value&1) continue;
        U wide=(value&6)==4;
        if((value&6) && (!wide || i==5)) goto fail;
        AT(W,reg)=0xffffffffU;
        if(wide) AT(W,reg+4)=0xffffffffU;
        U mask=AT(W,reg)&0xfffffff0U;
        if(wide) {
            mask|=(U)AT(W,reg+4)<<32;
            AT(W,reg+4)=d->saved[i+1];
        }
        AT(W,reg)=value;
        U span=wide?~mask+1:(W)(~mask+1);
        if(span) {
            U base=pciAllocate(w,pci,span);
            if(!base || (!wide && base+span>(1UL<<32))) goto fail;
            d->bar[i]=base; d->size[i]=span;
        }
        if(wide) i++;
    }
    for(U i=0;i<6;i++) if(d->bar[i]) {
        U reg=pci+16+4*i;
        AT(W,reg)=(W)d->bar[i]|(d->saved[i]&15);
        if((d->saved[i]&6)==4) AT(W,reg+4)=d->bar[i]>>32;
        if((AT(W,reg)&0xfffffff0U)!=(W)d->bar[i] ||
           ((d->saved[i]&6)==4 && AT(W,reg+4)!=(W)(d->bar[i]>>32))) goto fail;
    }
    return 1;
fail:
    w->count=mark;
    pciRestore(d);
    return 0;
}
