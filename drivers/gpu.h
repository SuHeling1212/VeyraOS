// EL1 bookkeeping, serialized by the device owner. GPU addresses are
// offsets in device apertures, never CPU pointers or physical DMA grants.
typedef struct { U owner,va,vram,bytes,last; } GpuBinding;
typedef struct {
    U owner,vaLimit,vramLimit,submitted,completed;
    GpuBinding *bindings;
    U count;
} GpuQueue;
static inline int gpuRange(U base,U bytes,U limit) {
    return bytes && !((base|bytes)&4095) && base<limit && bytes<=limit-base;
}
// One private address space and one exclusive VRAM partition per queue.
// Called before installing PTEs. Roll back the reservation if mapping fails.
static inline int gpuReserve(GpuQueue *q,U owner,U index,U va,U vram,U bytes) {
    if(!owner || owner!=q->owner || index>=q->count || q->bindings[index].bytes ||
       !gpuRange(va,bytes,q->vaLimit) || !gpuRange(vram,bytes,q->vramLimit)) return 0;
    for(U i=0;i<q->count;i++) {
        GpuBinding *b=q->bindings+i;
        if(!b->bytes) continue;
        if((va<b->va+b->bytes && b->va<va+bytes) ||
           (vram<b->vram+b->bytes && b->vram<vram+bytes)) return 0;
    }
    q->bindings[index]=(GpuBinding){owner,va,vram,bytes,0};
    return 1;
}
// Driver calls after validation and before ringing the doorbell. On a
// failed doorbell keep references until a verified device drain/reset.
static inline U gpuPinSubmission(GpuQueue *q,U owner,const U *indices,U n) {
    if(!owner || q->owner!=owner || !indices || !n || n>q->count ||
       q->submitted==~0UL) return 0;
    for(U i=0;i<n;i++)
        if(indices[i]>=q->count || q->bindings[indices[i]].owner!=owner) return 0;
    U seq=++q->submitted;
    for(U i=0;i<n;i++) q->bindings[indices[i]].last=seq;
    return seq;
}
// Only a device backend may supply a hardware-observed timeline value.
static inline int gpuObserve(GpuQueue *q,U seq) {
    if(seq<=q->completed || seq>q->submitted) return 0;
    q->completed=seq;
    return 1;
}
static inline int gpuCanUnmap(GpuQueue *q,U owner,U index) {
    return owner && owner==q->owner && index<q->count &&
           q->bindings[index].owner==owner && q->bindings[index].last<=q->completed;
}
