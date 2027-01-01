// Freestanding AArch64 PID 1 for the comparison VM only.
typedef long L;
static L sys(L n,L a,L b,L c,L d,L e) {
 register L x0 asm("x0")=a,x1 asm("x1")=b,x2 asm("x2")=c,x3 asm("x3")=d,x4 asm("x4")=e,x8 asm("x8")=n,x5 asm("x5")=0;
 asm volatile("svc 0":"+r"(x0):"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5),"r"(x8):"memory");
 return x0;
}
static void number(L x){
 char b[32];int n=31;b[n]=10;
 do {b[--n]='0'+x%10;x/=10;}while(x);
 sys(64,1,(L)(b+n),32-n,0,0);
}
static L mem(void){
 L info[32];sys(179,(L)info,0,0,0,0);
 return info[5]*(*(unsigned*)(info+13))/1024;
}
void _start(void){
 L error=0,count=0,initial=mem(),one=0;
 for(;;){
 L stack=0;
#ifdef THREAD

 stack=sys(222,0,4096,3,34,-1);
 if(stack<0) {error=-stack;break;}
 stack+=4096;
#endif
 register L x0 asm("x0")=stack?0x10f00:17,x1 asm("x1")=stack,x8 asm("x8")=220;
 asm volatile("svc 0\n cbnz x0,1f\n str xzr,[sp,#-16]!\n 2: mov x0,0\n mov x1,0\n mov x2,0\n mov x3,0\n mov x4,0\n mov x8,73\n svc 0\n b 2b\n 1:":"+r"(x0):"r"(x1),"r"(x8):"memory");
 if(x0<0) {error=-x0;break;}
 count++;
 if(count==100) {sys(124,0,0,0,0,0);one=mem();}
 }
 L pause[2]={0,300000000};
 sys(101,(L)pause,0,0,0,0);
 sys(64,1,(L)"RESULT\n",7,0,0);
 number(initial);number(one);number(count);number(mem());number(error);
#ifndef THREAD
 sys(129,-1,9,0,0,0);
 while(sys(260,-1,0,0,0,0)>0){}
 sys(101,(L)pause,0,0,0,0);
 number(mem());
#endif
 sys(142,0xfee1dead,672274793,0x4321fedc,0,0);
 for(;;){}
}
