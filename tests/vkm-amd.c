// No mock ECAM. Only test rejection paths before the first device read.
#include <assert.h>
#include "../modules/amdgpu.c"
int main(void) {
    assert(!vkm_init(0,1));
    assert(!vkm_probe(0) && !vkm_probe(0x3efff000UL));
    assert(!vkm_probe(0x40000000UL) && !vkm_probe(0x3f000001UL));
    assert(!vkm_bar(0x3f000000UL,6) && !vkm_bar(~0UL,0));
}
