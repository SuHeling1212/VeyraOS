#include "graph.h"
// ABI 2. Little-endian AArch64. IDs 1..4 are init, exit, probe/bind, event/post.
static int vkResolve(const volatile U *h,U bytes,U base,U *entries,U module) {
    if(bytes<112 || bytes>4208 || h[0]!=0x314d4b56 || h[1]!=2 ||
       h[2]!=183 || (module!=1 && module!=2) || h[3]!=module ||
       h[4]!=(module==1?2UL:0UL) || !h[5] || h[5]%4 ||
       h[5]!=bytes-112 || base%4096 || base+4095<base) return 0;
    U seen=0;
    for(U i=0;i<4;i++) {
        U id=h[6+i*2],off=h[7+i*2];
        if(!id || id>4 || off>=h[5] || off%4 || (seen&(1UL<<id))) return 0;
        seen|=1UL<<id;
        entries[id-1]=base+off;
    }
    return 1;
}

// ABI 3 adds a module version and up to eight (provider, minimum version)
// pairs to the four-entry ABI 2 directory. No caller-supplied pointers.
static int vkDecode(const volatile U *h,U bytes,U base,VkNode *n) {
    if(bytes<112 || bytes>256+VK_TEXT || base%4096 || base+VK_TEXT<base ||
       h[0]!=0x314d4b56 || h[2]!=183 || !h[3] || h[3]>0xffffffffUL) return 0;
    n->id=h[3]; n->abi=h[1]; n->bytes=h[5]; n->ready=0;
    if(n->abi==2) {
        n->version=1; n->header=112; n->count=h[4]?1:0;
        n->needs[0].id=h[4]; n->needs[0].minimum=1;
        return vkResolve(h,bytes,base,n->entry,n->id);
    }
    if(n->abi!=3 || bytes<256 || !h[4] || h[4]>0xffffffffUL ||
       !n->bytes || n->bytes%4 || n->bytes!=bytes-256 ||
       h[14]>VK_DEPS || h[15]) return 0;
    n->header=256; n->version=h[4]; n->count=h[14];
    U seen=0;
    for(U i=0;i<4;i++) {
        U id=h[6+i*2],off=h[7+i*2];
        if(!id || id>4 || off>=n->bytes || off%4 || (seen&(1UL<<id))) return 0;
        seen|=1UL<<id;
        n->entry[id-1]=base+off;
    }
    for(U i=0;i<VK_DEPS;i++) {
        U id=h[16+i*2],version=h[17+i*2];
        if(i>=n->count) {
            if(id || version) return 0;
        } else {
            if(!id || !version || id>0xffffffffUL || version>0xffffffffUL) return 0;
            n->needs[i].id=id; n->needs[i].minimum=version;
        }
    }
    if(n->id==3 && n->count) return 0;
    // Device-specific adapter expects queue functions as its first import.
    return n->id!=1 || (n->count && n->needs[0].id==2);
}
