#ifndef VEYRA_RAM_MIB
#define VEYRA_RAM_MIB 320
#endif
#if VEYRA_RAM_MIB < 320 || VEYRA_RAM_MIB > 1024 || VEYRA_RAM_MIB % 2
#error unsupported RAM size for the 1 GiB identity map
#endif
#ifdef VEYRA_VKM
#define POOL_BASE 0x45800000
#else
#define POOL_BASE 0x45600000
#endif
#define ACTIVE_HEAD 0x45420000
#define EXTENTS ((VEYRA_RAM_MIB-((POOL_BASE-0x40000000)>>20))/2)

// Two EL1-only L1 windows in the 39-bit address space. The user thread
// stack allocator must stop below these entries.
#define KERNEL_META_BASE 0x7f80000000
#define KERNEL_HEAP_BASE 0x7fc0000000
#define KERNEL_VA_END 0x8000000000

// A small emergency margin in the SAME physical pool, only for the elastic
// EL1 runtime. Not a separate heap or fixed quota on process count.
#ifdef VEYRA_EL1_HEAP
#define KERNEL_RESERVE_EXTENTS 2
#else
#define KERNEL_RESERVE_EXTENTS 0
#endif
#define KERNEL_RESERVE_OWNER 0xfffdUL
