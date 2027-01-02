// Read-only host validator for actual packages. Never executes their code.
#include <stdio.h>
typedef unsigned long U;
#include "../modules/format.h"
int main(int argc,char **argv) {
    if(argc<2 || argc>VK_MAX+1) return VK_INVALID;
    VkGraph g={.count=(U)argc-1};
    for(U i=1;i<=g.count;i++) {
        U data[(VK_TEXT+256)/8+1];
        FILE *f=fopen(argv[i],"rb");
        if(!f) return VK_INVALID;
        size_t length=fread(data,1,sizeof data,f);
        int bad=ferror(f);
        fclose(f);
        if(bad || !vkDecode(data,length,0x45700000UL+(i-1)*VK_TEXT,g.nodes+i))
            return VK_INVALID;
    }
    int result=vkPlan(&g);
    if(result) return result;
    for(U i=0;i<g.count;i++) {
        VkNode *n=&g.nodes[g.order[i]];
        n->ready=1;
        printf("%lu\n",n->id);
    }
    for(U i=g.count;i;i--) {
        U slot=g.order[i-1];
        if(!vkCanStop(&g,slot)) return VK_INVALID;
        g.nodes[slot].ready=0;
    }
    return VK_OK;
}
