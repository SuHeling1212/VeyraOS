#ifndef VEYRA_RAM_MIB
#define VEYRA_RAM_MIB 320
#endif
#if VEYRA_RAM_MIB < 320 || VEYRA_RAM_MIB > 1024 || VEYRA_RAM_MIB % 2
#error unsupported RAM size for the 1 GiB identity map
#endif
#define SLOT_BASE 0x48200000
// One context per 4 MiB configured RAM. Each needs a stack L2 slot.
#define CONTEXT_COUNT (VEYRA_RAM_MIB / 4 + 16)
#if CONTEXT_COUNT > 512-160
#error thread stacks exceed user translation table
#endif
#define LINKS_BASE (SLOT_BASE+16384*CONTEXT_COUNT)
#define UDP_BASE (LINKS_BASE+4096*CONTEXT_COUNT)
#define META_BLOCKS ((29696*CONTEXT_COUNT+2097151)/2097152)
#define EXTENTS ((VEYRA_RAM_MIB-154)/2-META_BLOCKS)
