/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GPU_UNLOCK_UEFI_COMPAT_H
#define GPU_UNLOCK_UEFI_COMPAT_H

#include "uefi.h"

typedef UINT8 u8;
typedef UINT16 u16;
typedef INT16 s16;
typedef UINT32 u32;
typedef INT32 s32;
typedef UINT64 u64;
typedef INT64 s64;
typedef UINT64 dma_addr_t;
typedef UINT64 resource_size_t;
typedef UINT64 ktime_t;
typedef UINT64 gfp_t;

#define __iomem
#define __init
#define __exit
#define __user
#define likely(x) (x)
#define unlikely(x) (x)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define min_t(type, a, b) ((type)(a) < (type)(b) ? (type)(a) : (type)(b))
#define lower_32_bits(v) ((u32)(v))
#define upper_32_bits(v) ((u32)((u64)(v) >> 32))
#define DMA_BIT_MASK(n) ((1ull << (n)) - 1)
#define MODULE_FIRMWARE(name)
#define THIS_MODULE ((void *)0)
#define GFP_KERNEL 0
#define __KERNEL__ 1
#define LINUX_VERSION_CODE KERNEL_VERSION(6, 1, 0)
#define KERNEL_VERSION(a, b, c) (((a) << 16) + ((b) << 8) + (c))

#define EIO 5
#define ENOENT 2
#define ENOMEM 12
#define EBUSY 16
#define ENODEV 19
#define EINVAL 22
#define ERANGE 34
#define EAGAIN 11
#define EPROTO 71
#define EBADMSG 74
#define EOVERFLOW 75
#define EOPNOTSUPP 95
#define ETIMEDOUT 110
#define EALREADY 114
#define ENOSPC 28

#define PCI_VENDOR_ID 0x00
#define PCI_DEVICE_ID 0x02
#define PCI_COMMAND 0x04
#define PCI_COMMAND_IO 0x1
#define PCI_COMMAND_MEMORY 0x2
#define PCI_COMMAND_MASTER 0x4
#define PCI_STATUS 0x06
#define PCI_STATUS_CAP_LIST 0x10
#define PCI_CACHE_LINE_SIZE 0x0c
#define PCI_LATENCY_TIMER 0x0d
#define PCI_BASE_ADDRESS_0 0x10
#define PCI_ROM_ADDRESS 0x30
#define PCI_CAPABILITY_LIST 0x34
#define PCI_INTERRUPT_LINE 0x3c
#define PCI_CAP_ID_PM 0x01
#define PCI_CAP_ID_EXP 0x10
#define PCI_PM_CTRL 0x04
#define PCI_PM_CTRL_STATE_MASK 0x3
#define PCI_EXP_DEVCAP 0x04
#define PCI_EXP_DEVCAP_FLR (1u << 28)
#define PCI_EXP_DEVCTL 0x08
#define PCI_EXP_DEVCTL_FLR 0x8000
#define PCI_EXP_DEVSTA 0x0a
#define PCI_EXP_DEVSTA_TRPND 0x20
#define PCI_EXP_DEVCTL2 0x28
#define PCI_D0 0
#define PCI_UNKNOWN 5
#define PCI_DEV_FLAGS_NO_FLR_RESET (1u << 10)
#define IORESOURCE_MEM 0x200

struct list_head {
	unsigned int count;
};
static inline bool list_empty(const struct list_head *head) { return !head->count; }
#define spin_lock_irqsave(lock, flags) do { (void)(lock); (flags) = 0; } while (0)
#define spin_unlock_irqrestore(lock, flags) do { (void)(lock); (void)(flags); } while (0)

struct pci_dev;
struct device {
	u64 *dma_mask;
	u64 coherent_dma_mask;
	struct list_head devres_head;
	int devres_lock;
	bool scope;
	struct pci_dev *pdev;
};

struct gu_uefi_dma;
struct pci_dev {
	struct device dev;
	u16 vendor;
	u16 device;
	int current_state;
	int pm_cap;
	int pcie_cap;
	unsigned int dev_flags;
	int refs;
	EFI_HANDLE handle;
	EFI_PCI_IO_PROTOCOL *pci;
	UINTN segment, bus, device_number, function;
	u64 bar_base;
	u64 bar_size;
	u64 dma_mask;
	u64 mmio_base;
	bool owned;
	bool region;
	bool enabled;
	bool bar_mapped;
	bool saved;
	bool fault;
	bool retained;
	bool flr_done;
	unsigned int dma_count;
	u16 saved_command;
	u32 saved_bars[6];
	u32 saved_rom;
	u16 saved_cache_latency;
	u8 saved_interrupt_line;
	u16 saved_devctl;
	u16 saved_devctl2;
	struct gu_uefi_dma *dma;
	char name[24];
};
struct firmware {
	size_t size;
	const u8 *data;
};

void gu_log(const char *format, ...);
void gu_stall(UINTN microseconds);
void *gu_alloc(size_t size);
void gu_free(void *memory);
EFI_STATUS gu_load_file(const char *name, const void **data, size_t *size);
void gu_release_file(const void *data);
bool gu_device_fault(const struct pci_dev *pdev);
void gu_device_fail(struct pci_dev *pdev);
bool gu_device_retained(const struct pci_dev *pdev);
void gu_device_retain(struct pci_dev *pdev);

#define dev_err(dev, ...) gu_log(__VA_ARGS__)
#define dev_info(dev, ...) gu_log(__VA_ARGS__)
#define dev_dbg(dev, ...) gu_log(__VA_ARGS__)
#define pr_err(...) gu_log(__VA_ARGS__)
#define pr_info(...) gu_log(__VA_ARGS__)
#define pr_debug(...) gu_log(__VA_ARGS__)

void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
void *memchr(const void *, int, size_t);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t);
size_t strlen(const char *);
size_t strnlen(const char *, size_t);
char *strchrnul(const char *, int);
int strncasecmp(const char *, const char *, size_t);

void *devres_open_group(struct device *, void *, gfp_t);
int devres_release_group(struct device *, void *);
void usleep_range(unsigned long min_us, unsigned long max_us);
ktime_t ktime_get(void);
static inline ktime_t ktime_add_us(ktime_t time, unsigned long delta) { return time + delta; }
static inline int ktime_compare(ktime_t a, ktime_t b) { return a > b ? 1 : a < b ? -1 : 0; }
u32 readl(const void *address);
void writel(u32 value, void *address);
void memcpy_fromio(void *dest, const void *src, size_t size);
void *dma_alloc_coherent(struct device *, size_t, dma_addr_t *, gfp_t);
void dma_free_coherent(struct device *, size_t, void *, dma_addr_t);
int dma_set_mask(struct device *, u64);
int dma_set_coherent_mask(struct device *, u64);
void dma_wmb(void);
void *kzalloc(size_t, gfp_t);
void *kvcalloc(size_t, size_t, gfp_t);
void *kvmalloc(size_t, gfp_t);
#define kfree gu_free
#define kvfree gu_free
int request_firmware(const struct firmware **, const char *, struct device *);
void release_firmware(const struct firmware *);
void __module_get(void *);
int pci_read_config_word(struct pci_dev *, int, u16 *);
int pci_read_config_dword(struct pci_dev *, int, u32 *);
int pci_write_config_word(struct pci_dev *, int, u16);
int pcie_capability_read_word(struct pci_dev *, int, u16 *);
int pcie_capability_read_dword(struct pci_dev *, int, u32 *);
int pci_is_pcie(struct pci_dev *);
int pci_select_bars(struct pci_dev *, int);
int pci_request_region(struct pci_dev *, int, const char *);
void pci_release_region(struct pci_dev *, int);
int aperture_remove_conflicting_pci_devices(struct pci_dev *, const char *);
int remove_conflicting_pci_framebuffers(struct pci_dev *, const char *);
int pci_enable_device_mem(struct pci_dev *);
void pci_disable_device(struct pci_dev *);
resource_size_t pci_resource_len(struct pci_dev *, int);
void *pci_iomap(struct pci_dev *, int, unsigned long);
void pci_iounmap(struct pci_dev *, void *);
int pci_save_state(struct pci_dev *);
void pci_restore_state(struct pci_dev *);
void pci_set_master(struct pci_dev *);
void pci_clear_master(struct pci_dev *);
int pcie_flr(struct pci_dev *);
struct pci_dev *pci_dev_get(struct pci_dev *);
void pci_dev_put(struct pci_dev *);

#endif
