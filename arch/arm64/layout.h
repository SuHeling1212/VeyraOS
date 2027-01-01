// Shared by the exception trampoline and C allocator. The first 132 MiB
// cover kernel, hardware buffers and context metadata. Top 24 MiB: frames.
#ifndef VEYRA_RAM_MIB
#define VEYRA_RAM_MIB 320
#endif
#if VEYRA_RAM_MIB < 320 || VEYRA_RAM_MIB > 1024 || VEYRA_RAM_MIB % 2
#error unsupported RAM size for the 1 GiB identity map
#endif
#define SLOT_BASE 0x48200000
#define EXTENTS ((VEYRA_RAM_MIB - 156) / 2)
// Bound by UDP endpoints below the DTB. Native threads need one extent.
#if EXTENTS < 96
#define CONTEXT_COUNT EXTENTS
#else
#define CONTEXT_COUNT 96
#endif
