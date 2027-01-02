#ifndef VEYRA_V3D_FDT_H
#define VEYRA_V3D_FDT_H
/* Board-independent, read-only V3D resource discovery. No MMIO, clock,
 * power, DMA, or interrupt state is changed by interpreting a firmware FDT.
 * Hardware descriptions: Raspberry Pi bcm2711/bcm2712 trees and the Linux
 * brcm,2711-v3d / brcm,2712-v3d binding. */
typedef unsigned char V3Byte;
typedef unsigned int V3Word;
typedef unsigned long long V3U;
typedef struct { V3U base,size; } V3Range;
typedef struct {
    V3U board,generation,enabled;
    V3Range hub,core,sms;
    V3U irqCells,hasClock,hasPower,ramWindow;
} V3Description;
typedef struct { const V3Byte *p; V3Word n; } V3Span;
typedef struct {
    V3Span compatible,reg,names,ranges,status,interrupts,clocks,power,type;
    V3Word ac,sc,seen;
    int reservedRoot;
    int rangesPresent,children;
} V3Node;
static V3Word v3be(const V3Byte *p) {
    return ((V3Word)p[0]<<24)|((V3Word)p[1]<<16)|((V3Word)p[2]<<8)|p[3];
}
static V3Word v3length(const char *s) {
    V3Word n=0;while(s[n])n++;return n;
}
static int v3same(V3Span s,const char *name) {
    V3Word n=v3length(name);
    if(s.n!=n)return 0;
    for(V3Word i=0;i<n;i++)if(s.p[i]!=(V3Byte)name[i])return 0;
    return 1;
}
static int v3item(V3Span list,V3Word *offset,V3Span *out) {
    V3Word begin=*offset,i=begin;
    while(i<list.n&&list.p[i])i++;
    if(begin==list.n||i==list.n)return 0;
    out->p=list.p+begin;out->n=i-begin;*offset=i+1;return 1;
}
static int v3has(V3Span list,const char *name) {
    V3Word offset=0;V3Span item;int match=0;
    while(v3item(list,&offset,&item))if(v3same(item,name))match=1;
    return offset==list.n&&match;
}
static int v3enabled(V3Node *node) {
    if(!(node->seen&64U))return 1;
    V3Word offset=0;V3Span value;
    return v3item(node->status,&offset,&value)&&offset==node->status.n&&
           (v3same(value,"okay")||v3same(value,"ok"));
}
static int v3once(V3Node *n,V3Word bit) {
    if(n->seen&bit)return 0;
    n->seen|=bit;return 1;
}
static int v3cells(V3Word n) { return n==1||n==2; }
static V3U v3read(const V3Byte *p,V3Word n) {
    return n==2?((V3U)v3be(p)<<32)|v3be(p+4):v3be(p);
}
/* Translate a whole window through each ancestor bus. Missing ranges are
 * not identity mappings. Reject truncated, overlapping, or ambiguous ranges. */
static int v3translate(V3Node *stack,V3Word parent,V3Range *window) {
    for(V3Word bus=parent;bus>0;bus--) {
        V3Node *n=stack+bus;
        if(!n->rangesPresent)return 0;
        if(!n->ranges.n)continue;
        V3Word ac=n->ac,pa=stack[bus-1].ac,sc=n->sc;
        if(!v3cells(ac)||!v3cells(pa)||!v3cells(sc))return 0;
        V3Word stride=4*(ac+pa+sc);
        if(n->ranges.n%stride)return 0;
        V3U mapped=0;int matches=0;
        for(V3Word i=0;i<n->ranges.n;i+=stride) {
            const V3Byte *p=n->ranges.p+i;
            V3U from=v3read(p,ac),to=v3read(p+4*ac,pa),size=v3read(p+4*(ac+pa),sc);
            if(!size||from+size<from||to+size<to)return 0;
            if(window->base>=from&&window->base-from<size&&window->size<=size-(window->base-from)) {
                mapped=to+(window->base-from);matches++;
            }
        }
        if(matches!=1)return 0;
        window->base=mapped;
    }
    return window->size&&window->base+window->size>=window->base;
}
// This bootstrap uses this physical arena because the current Virel
// native runtime ABI fixes virtual addresses; Pi reserves a checked low physical arena.
#define PI_ARENA_LO 0x20000000ULL
#define PI_ARENA_HI 0x25400000ULL
static int v3memoryRange(V3Node *stack,V3Word depth,int reserved) {
    V3Node *n=stack+depth;V3Word ac=stack[depth-1].ac,sc=stack[depth-1].sc;
    if(!v3cells(ac)||!v3cells(sc))return -1;
    V3Word stride=4*(ac+sc);
    if(n->reg.n%stride)return -1;
    for(V3Word i=0;i<n->reg.n;i+=stride) {
        V3U base=v3read(n->reg.p+i,ac),size=v3read(n->reg.p+i+4*ac,sc);
        if(base+size<base)return -1;
        if(!size){if(reserved)return -1;continue;}
        if(reserved ? (base<PI_ARENA_HI&&PI_ARENA_LO<base+size) :
                      (base<=PI_ARENA_LO&&base+size>=PI_ARENA_HI))return 1;
    }
    return 0;
}
static int v3reg(V3Node *stack,V3Word depth,V3Description *out) {
    V3Node *n=stack+depth;V3Word ac=stack[depth-1].ac,sc=stack[depth-1].sc;
    if(!v3cells(ac)||!v3cells(sc))return 0;
    V3Word stride=4*(ac+sc),offset=0,count=0,found=0;
    if(n->reg.n%stride)return 0;
    V3Span name;
    while(v3item(n->names,&offset,&name)) {
        if(count>=n->reg.n/stride)return 0;
        V3Range window={v3read(n->reg.p+count*stride,ac),v3read(n->reg.p+count*stride+4*ac,sc)};
        count++;
        V3Range *target=0;unsigned bit=0;
        if(v3same(name,"hub")) {target=&out->hub;bit=1;}
        else if(v3same(name,"core0")) {target=&out->core;bit=2;}
        else if(v3same(name,"sms")) {target=&out->sms;bit=4;}
        else continue;
        if((found&bit)||!v3translate(stack,depth-1,&window)||window.size<256||
           (window.base&3)||(window.size&3))return 0;
        *target=window;found|=bit;
    }
    if(offset!=n->names.n||count!=n->reg.n/stride||found!=(out->generation==71?7U:3U))return 0;
    V3Range a[3]={out->hub,out->core,out->sms};
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<i;j++)
        if(a[i].size&&a[j].size&&a[i].base<a[j].base+a[j].size&&a[j].base<a[i].base+a[i].size)return 0;
    return 1;
}
/* Return 1 for a described candidate (even disabled), 0 for no matching
 * device, -1 for malformed/ambiguous input. Never present a disabled node
 * as operational. Firmware-supplied bytes are read only inside total size. */
static int v3discover(const V3Byte *data,V3Word capacity,V3Description *result) {
    *result=(V3Description){0};
    if(capacity<40||v3be(data)!=0xd00dfeedU)return -1;
    V3Word total=v3be(data+4),structure=v3be(data+8),strings=v3be(data+12);
    V3Word sn=v3be(data+36),nn=v3be(data+32),reservations=v3be(data+16);
    if(total>capacity||total<40||total>1048576||v3be(data+20)!=17||
       structure<40||(structure&3)||structure>total||sn>total-structure||
       strings<40||strings>total||nn>total-strings||
       structure+sn>strings||reservations<40||(reservations&7)||reservations>structure)return -1;
    int blocked=0,terminated=0;
    for(V3Word r=reservations;r+16<=structure;r+=16){
        V3U base=v3read(data+r,2),len=v3read(data+r+8,2);
        if(!base&&!len){terminated=1;break;}
        if(!len||base+len<base)return -1;
        if(base<PI_ARENA_HI&&PI_ARENA_LO<base+len)blocked=1;
    }
    if(!terminated)return -1;
    V3Word p=structure,end=structure+sn;
    V3Node stack[24];int depth=-1,rootSeen=0,have=0;
    V3Description candidate={0};V3U board=0;int ram=0;
    while(p+4<=end) {
        V3Word tag=v3be(data+p);p+=4;
        if(tag==1) {
            if(depth==23||(depth<0&&rootSeen))return -1;
            if(depth>=0)stack[depth].children=1;
            depth++;rootSeen=1;
            V3Word start=p;while(p<end&&data[p])p++;
            if(p==end||(depth==0&&p!=start))return -1;
            p=(p+4)&~3U;if(p>end)return -1;
            stack[depth]=(V3Node){0};stack[depth].ac=2;stack[depth].sc=1;
            V3Span nodeName={data+start,0};while(start+nodeName.n<end&&data[start+nodeName.n])nodeName.n++;
            stack[depth].reservedRoot=depth==1&&v3same(nodeName,"reserved-memory");
        } else if(tag==3) {
            if(depth<0||stack[depth].children||p+8>end)return -1;
            V3Word length=v3be(data+p),off=v3be(data+p+4);p+=8;
            if(length>end-p||off>=nn)return -1;
            V3Word k=off;while(k<nn&&data[strings+k])k++;
            if(k==nn)return -1;
            V3Span key={data+strings+off,k-off},value={data+p,length};
            V3Node *n=stack+depth;
            if(v3same(key,"#address-cells")){if(length!=4||!v3once(n,1))return -1;n->ac=v3be(value.p);}
            else if(v3same(key,"#size-cells")){if(length!=4||!v3once(n,2))return -1;n->sc=v3be(value.p);}
            else if(v3same(key,"compatible")){if(!v3once(n,4))return -1;n->compatible=value;}
            else if(v3same(key,"reg")){if(!v3once(n,8))return -1;n->reg=value;}
            else if(v3same(key,"reg-names")){if(!v3once(n,16))return -1;n->names=value;}
            else if(v3same(key,"ranges")){if(!v3once(n,32))return -1;n->ranges=value;n->rangesPresent=1;}
            else if(v3same(key,"status")){if(!v3once(n,64))return -1;n->status=value;}
            else if(v3same(key,"interrupts")){if(!v3once(n,128))return -1;n->interrupts=value;}
            else if(v3same(key,"clocks")){if(!v3once(n,256))return -1;n->clocks=value;}
            else if(v3same(key,"power-domains")){if(!v3once(n,512))return -1;n->power=value;}
            else if(v3same(key,"device_type")){if(!v3once(n,1024))return -1;n->type=value;}
            p=(p+length+3)&~3U;if(p>end)return -1;
        } else if(tag==2) {
            if(depth<0)return -1;
            V3Node *n=stack+depth;
            if(depth==1&&v3has(n->type,"memory")&&v3enabled(n)&&v3memoryRange(stack,1,0)==1)ram=1;
            if(depth==2&&stack[1].reservedRoot&&v3enabled(n)&&n->reg.n) {
                if(!stack[1].rangesPresent||stack[1].ranges.n||v3memoryRange(stack,2,1)!=0)blocked=1;
            }
            V3U which=v3has(n->compatible,"brcm,2711-v3d")?42:
                         v3has(n->compatible,"brcm,2712-v3d")?71:0;
            if(which) {
                if(depth==0||have)return -1;
                candidate.generation=which;candidate.enabled=1;
                for(int i=0;i<=depth;i++)if(!v3enabled(stack+i))candidate.enabled=0;
                if(n->interrupts.n%4||!v3reg(stack,(V3Word)depth,&candidate))return -1;
                candidate.irqCells=n->interrupts.n/4;
                candidate.hasClock=n->clocks.n!=0;candidate.hasPower=n->power.n!=0;
                have=1;
            }
            if(depth==0) {
                int b4=v3has(n->compatible,"brcm,bcm2711"),b5=v3has(n->compatible,"brcm,bcm2712");
                if(b4&&b5)return -1;
                board=b4?4:b5?5:0;
            }
            depth--;
        } else if(tag==9) {
            if(depth!=-1||!rootSeen)return -1;
            candidate.board=board;candidate.ramWindow=ram&&!blocked;
            if(!have){*result=candidate;return 0;}
            if((board==4&&candidate.generation!=42)||(board==5&&candidate.generation!=71)||!board)return -1;
            *result=candidate;return 1;
        } else if(tag!=4)return -1;
    }
    return -1;
}
#endif
