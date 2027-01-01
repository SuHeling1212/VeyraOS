// QEMU private link. One UDP endpoint per process, four queued frames.
// A peer is selected only by a successfully delivered datagram.
#define LOCAL_IP 0xc0000202U
#define ENDPOINT(s) (UDP_BASE+9216UL*((s)-2))
#define OWNER(e) AT(U,e)
#define PORT(e) AT(H,(e)+8)
#define HEAD(e) AT(B,(e)+10)
#define COUNT(e) AT(B,(e)+11)
#define PEER(e) ((e)+32)
#define PACKET(e,i) ((e)+128+2048*((i)%4))
#define OCTET(x) AT(B,(x))
static U be16(U p) { return (OCTET(p)<<8)|OCTET(p+1); }
static U be32(U p) { return (be16(p)<<16)|be16(p+2); }
static void put16(U p,U v) { OCTET(p)=v>>8; OCTET(p+1)=v; }
static void put32(U p,U v) { put16(p,v>>16); put16(p+2,v); }
static void copyOctets(U dst,U src,U n) {
    for(U i=0;i<n;i++) OCTET(dst+i)=OCTET(src+i);
}
static U checksum16(U p,U n,U sum) {
    for(;n>=2;n-=2,p+=2) sum+=be16(p);
    if(n) sum+=OCTET(p)<<8;
    while(sum>>16) sum=(sum>>16)+(sum&65535);
    return (~sum)&65535;
}
static U udpCheck(U ip,U len) {
    U sum=17+len;
    for(U i=12;i<20;i+=2) sum+=be16(ip+i);
    return checksum16(ip+20,len,sum);
}
static U listener(U port) {
    for(U i=2;i<LIMIT;i++) {
        U e=ENDPOINT(i);
        if(OWNER(e)&&PORT(e)==port) return e;
    }
    return 0;
}
U virel_u64_1_udpClose(U task) {
    U s=taskSlot(task);
    if(!s || OWNER(ENDPOINT(s))!=task) return 0;
    clearWords(ENDPOINT(s),9216);
    BOUND--;
    return 1;
}
static void inputFrame(U dev,U f,U n) {
    U ip=f+14;
    if(be16(f+12)==0x0806) {
        if(n<42||be32(ip)!=0x00010800||be32(ip+4)!=0x06040001||
           be32(ip+24)!=LOCAL_IP||AT(H,TXQ+258)!=AT(H,TXQ+514)) return;
        fence();
        U out=TXBUF+HDR;
        copyOctets(out,f+6,6);
        put16(out+12,0x0806);
        copyOctets(out+14,ip,6);
        put16(out+20,2);
        copyOctets(out+22,dev+256,6);
        put32(out+28,LOCAL_IP);
        copyOctets(out+32,ip+8,10);
        for(U i=42;i<60;i++) OCTET(out+i)=0;
        transmit(dev,60);
        return;
    }
    if(n<42||be16(f+12)!=0x0800||OCTET(ip)!=0x45||OCTET(ip+9)!=17||
       !OCTET(ip+8)||(be16(ip+6)&0xbfff)||be32(ip+16)!=LOCAL_IP||
       checksum16(ip,20,0)!=0) return;
    U udp=ip+20,len=be16(udp+4);
    if(len<8||len+20!=be16(ip+2)||len+34>n||!be16(udp)||
       (be16(udp+6)&&udpCheck(ip,len)!=0)) return;
    U e=listener(be16(udp+2));
    if(!e||COUNT(e)>=4) return;
    copyOctets(PACKET(e,HEAD(e)+COUNT(e)),f,len+34);
    COUNT(e)++;
}
U virel_u64_0_udpPoll(void) {
    U dev=AT(U,NET);
    if(!dev||!BOUND) return 0;
    for(U i=0;i<8;i++) {
        U id=8,size=pullFrame(dev,&id);
        if(id==8) break;
        if(size>=HDR+14&&size<=HDR+1514) inputFrame(dev,RXBUF(id)+HDR,size-HDR);
        recycle(dev,id);
    }
    return 1;
}
U virel_u64_2_datagram(U task,U op) {
    U s=taskSlot(task),dev=AT(U,NET),pages[3];
    if(!dev||!s||!netPages(task,pages)) return 0;
    U e=ENDPOINT(s);
    if(op==21) {
        U port=BYTEWORD(0);
        if(!port||port>65535||OWNER(e)||listener(port)) return 0;
        clearWords(e,9216);
        OWNER(e)=task;
        PORT(e)=port;
        BOUND++;
        return 1;
    }
    if(OWNER(e)!=task) return 0;
    if(op==25) {
        U timeout=BYTEWORD(0);
        return timeout<=60000 ? timeout+1 : 0;
    }
    if(op==22) {
        if(!COUNT(e)) return 0;
        U f=PACKET(e,HEAD(e)),len=be16(f+38)-8;
        copyOctets(PEER(e),f+6,6);
        copyOctets(PEER(e)+6,f+26,4);
        copyOctets(PEER(e)+10,f+34,2);
        BYTEWORD(1)=be32(f+26);
        BYTEWORD(2)=be16(f+34);
        for(U i=0;i<len;i++) BYTEWORD(i+3)=OCTET(f+42+i);
        BYTEWORD(0)=len;
        HEAD(e)=(HEAD(e)+1)%4;
        COUNT(e)--;
        return len+1;
    }
    U len=BYTEWORD(0);
    if(op!=23||len>1472||!be16(PEER(e)+10)||AT(H,TXQ+258)!=AT(H,TXQ+514)) return 0;
    fence();
    U f=TXBUF+HDR,ip=f+14,udp=ip+20;
    copyOctets(f,PEER(e),6);
    put16(f+12,0x0800);
    put16(ip,0x4500);
    put16(ip+2,len+28);
    put32(ip+4,0x00004000);
    put16(ip+8,0x4011);
    put16(ip+10,0);
    put32(ip+12,LOCAL_IP);
    copyOctets(ip+16,PEER(e)+6,4);
    put16(ip+10,checksum16(ip,20,0));
    put16(udp,PORT(e));
    put16(udp+2,be16(PEER(e)+10));
    put16(udp+4,len+8);
    put16(udp+6,0);
    for(U i=0;i<len;i++) {
        U b=BYTEWORD(i+3);
        if(b>255) return 0;
        OCTET(udp+8+i)=b;
    }
    U check=udpCheck(ip,len+8);
    put16(udp+6,check?check:65535);
    U size=len+42;
    while(size<60) OCTET(f+size++)=0;
    transmit(dev,size);
    return len+1;
}
