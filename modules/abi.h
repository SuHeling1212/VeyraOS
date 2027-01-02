#ifndef VEYRA_VKM_ABI
#define VEYRA_VKM_ABI 3
// AAPCS64. Import addresses are valid only while this consumer is alive.
// IDs are persistent identities. An image position is never an identity.
typedef struct { unsigned long id,version,first,second; } VkImport;
unsigned long vkm_init(const VkImport *imports,unsigned long count);
unsigned long vkm_exit(void);
#endif
