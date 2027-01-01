#ifndef VEYRA_RAM_MIB
#define VEYRA_RAM_MIB 320
#endif
#if VEYRA_RAM_MIB < 320 || VEYRA_RAM_MIB > 1024 || VEYRA_RAM_MIB % 2
#error unsupported RAM size for the 1 GiB identity map
#endif
#define POOL_BASE 0x45600000
#define ACTIVE_HEAD 0x45420000
#define EXTENTS ((VEYRA_RAM_MIB-86)/2)
