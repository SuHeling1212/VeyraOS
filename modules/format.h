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
