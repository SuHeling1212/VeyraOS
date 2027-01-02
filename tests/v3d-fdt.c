#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include "../drivers/v3d_fdt.h"
int main(int argc,char **argv) {
    assert(argc==2||argc==3);
    FILE *file=fopen(argv[1],"rb");assert(file);
    V3Byte *bytes=malloc(1048576);assert(bytes);
    size_t n=fread(bytes,1,1048576,file);fclose(file);
    V3Description d;
    int result=v3discover(bytes,(V3Word)n,&d);
    if(argc==3&&!strcmp(argv[2],"reject")) { assert(result==-1);free(bytes);return 0; }
    if(argc==3&&!strcmp(argv[2],"absent")) { assert(result==0);free(bytes);return 0; }
    assert(result==1);
    assert(d.board==4||d.board==5);
    if(argc==3)assert(d.enabled==(V3U)atoi(argv[2]));
    if(d.board==4) {
        assert(d.generation==42&&d.hub.base==0xfec00000ULL&&d.core.base==0xfec04000ULL);
        assert(d.sms.size==0&&d.hub.size==0x4000&&d.core.size==0x4000);
    } else {
        assert(d.generation==71&&d.hub.base==0x1002000000ULL&&d.core.base==0x1002008000ULL);
        assert(d.sms.base==0x1002030800ULL&&d.sms.size==0x700);
    }
    printf("Pi %llu V3D %llu enabled=%llu hub=%llx core=%llx sms=%llx IRQ cells=%llu\n",
           d.board,d.generation,d.enabled,d.hub.base,d.core.base,d.sms.base,d.irqCells);
    assert(v3discover(bytes,39,&d)==-1);
    assert(v3discover(bytes,v3be(bytes+4)-1,&d)==-1);
    bytes[0]=0;assert(v3discover(bytes,(V3Word)n,&d)==-1);
    free(bytes);
}
