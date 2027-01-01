// One translation unit for the freestanding native object format.
#include "block.c"
#include "network.h"
#include "peripherals.h"
#include "datagram.h"
#ifdef TEST_PRESSURE
#include "../tests/pressure.h"
#endif

#ifdef TEST_KERNEL_RESERVE
#include "../tests/reserve.h"
#endif

#ifdef TEST_SURFACE
#include "../tests/surface.h"
#endif
