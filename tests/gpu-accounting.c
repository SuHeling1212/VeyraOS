#include <assert.h>
typedef unsigned long U;
#include "../drivers/gpu.h"
int main(void) {
    GpuBinding pages[2]={0};
    GpuQueue q={3,8192,8192,0,0,pages,2};
    assert(!gpuReserve(&q,2,0,0,0,4096));
    assert(gpuReserve(&q,3,0,0,4096,4096));
    assert(!gpuReserve(&q,3,1,4096,4096,4096));
    assert(!gpuReserve(&q,3,1,0,0,4096));
    assert(gpuReserve(&q,3,1,4096,0,4096));
    U ids[]={0,2};
    assert(!gpuPinSubmission(&q,3,ids,2) && !q.submitted && !pages[0].last);
    ids[1]=1;
    assert(gpuPinSubmission(&q,3,ids,2)==1);
    assert(!gpuCanUnmap(&q,3,1));
    assert(!gpuObserve(&q,2));
    assert(gpuObserve(&q,1) && !gpuObserve(&q,1));
    assert(gpuCanUnmap(&q,3,1) && !gpuCanUnmap(&q,4,1));
}
