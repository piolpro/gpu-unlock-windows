// SPDX-License-Identifier: GPL-2.0-only
#include "platform.h"

#define GU_DMA_CHUNK 0x10000

struct gu_uefi_dma {
	struct gu_uefi_dma *next;
	void *cpu;
	dma_addr_t dma;
	void *mapping;
	UINTN pages;
	bool mapped;
};

static struct pci_dev *gu_devices[GU_MAX_DEVICES];
static bool gu_module_held;

int gu_register_device(struct pci_dev *pdev)
{
	for (size_t i = 0; i < GU_MAX_DEVICES; i++) {
		if (!gu_devices[i]) {
			gu_devices[i] = pdev;
			pdev->mmio_base = 0x400000000000ull + (u64)i * 0x100000000ull;
			return 0;
		}
	}
	return -ENOSPC;
}

bool gu_module_retained(void)
{
	return gu_module_held;
}

void *devres_open_group(struct device *dev, void *id, gfp_t flags)
{
	(void)flags;
	if (id || dev->scope)
		return NULL;
	dev->scope = true;
	return &dev->scope;
}

int devres_release_group(struct device *dev, void *group)
{
	if (group != &dev->scope || !dev->scope)
		return -EINVAL;
	dev->scope = false;
	return 0;
}

void usleep_range(unsigned long min_us, unsigned long max_us)
{
	(void)max_us;
	gu_stall(min_us);
}

ktime_t ktime_get(void)
{
	return gu_time_us();
}

static struct pci_dev *mmio_device(const void *address, u64 *offset)
{
	UINTN value = (UINTN)address;

	for (size_t i = 0; i < GU_MAX_DEVICES; i++) {
		struct pci_dev *pdev = gu_devices[i];
		UINTN base;

		if (!pdev || !pdev->bar_mapped)
			continue;
		base = (UINTN)pdev->mmio_base;
		if (value >= base && value - base < pdev->bar_size) {
			*offset = value - base;
			return pdev;
		}
	}
	return NULL;
}

u32 readl(const void *address)
{
	u64 offset;
	struct pci_dev *pdev = mmio_device(address, &offset);
	u32 value = ~0u;

	if (!pdev || (offset & 3) || offset > pdev->bar_size - 4 ||
	    !pdev->pci || !pdev->pci->Mem.Read ||
	    EFI_ERROR(pdev->pci->Mem.Read(pdev->pci, EfiPciIoWidthUint32, 0,
					 offset, 1, &value))) {
		gu_device_fail(pdev);
		return ~0u;
	}
	return value;
}

void writel(u32 value, void *address)
{
	u64 offset;
	struct pci_dev *pdev = mmio_device(address, &offset);

	if (!pdev || (offset & 3) || offset > pdev->bar_size - 4 ||
	    !pdev->pci || !pdev->pci->Mem.Write ||
	    EFI_ERROR(pdev->pci->Mem.Write(pdev->pci, EfiPciIoWidthUint32, 0,
					  offset, 1, &value)))
		gu_device_fail(pdev);
}

void memcpy_fromio(void *dest, const void *src, size_t size)
{
	u64 offset;
	struct pci_dev *pdev = mmio_device(src, &offset);
	size_t done = 0;

	memset(dest, 0, size);
	if (!pdev || offset > pdev->bar_size || size > pdev->bar_size - offset) {
		gu_device_fail(pdev);
		return;
	}
	while (done < size) {
		UINTN count = size - done;
		if (count > GU_DMA_CHUNK)
			count = GU_DMA_CHUNK;
		if (!pdev->pci || !pdev->pci->Mem.Read ||
		    EFI_ERROR(pdev->pci->Mem.Read(pdev->pci, EfiPciIoWidthUint8, 0,
						 offset + done, count,
						 (u8 *)dest + done))) {
			gu_device_fail(pdev);
			return;
		}
		done += count;
	}
}

void *dma_alloc_coherent(struct device *dev, size_t size, dma_addr_t *dma, gfp_t flags)
{
	struct pci_dev *pdev;
	struct gu_uefi_dma *entry;
	UINTN pages, mapped;
	EFI_STATUS status;

	(void)flags;
	if (!dev || !dev->pdev || !dev->dma_mask || !size || size > 128ull << 20 ||
	    *dev->dma_mask != DMA_BIT_MASK(32) ||
	    dev->coherent_dma_mask != DMA_BIT_MASK(32))
		return NULL;
	pdev = dev->pdev;
	if (!pdev->owned || pdev->fault || pdev->retained)
		return NULL;
	entry = gu_alloc(sizeof(*entry));
	if (!entry)
		return NULL;
	pages = (size + 4095) / 4096;
	status = pdev->pci->AllocateBuffer(pdev->pci, AllocateAnyPages,
					 EfiBootServicesData, pages, &entry->cpu, 0);
	if (EFI_ERROR(status) || !entry->cpu)
		goto fail;
	memset(entry->cpu, 0, pages << 12);
	mapped = pages << 12;
	status = pdev->pci->Map(pdev->pci, EfiPciIoOperationBusMasterCommonBuffer,
				entry->cpu, &mapped, &entry->dma, &entry->mapping);
	if (!EFI_ERROR(status))
		entry->mapped = true;
	if (EFI_ERROR(status) || mapped != (pages << 12) || !entry->dma ||
	    (entry->dma & 4095) || entry->dma > 0xffffffffull ||
	    (u64)pages * 4096 - 1 > 0xffffffffull - entry->dma) {
		if (entry->mapped)
			pdev->pci->Unmap(pdev->pci, entry->mapping);
		if (entry->cpu)
			pdev->pci->FreeBuffer(pdev->pci, pages, entry->cpu);
		goto fail;
	}
	entry->pages = pages;
	entry->next = pdev->dma;
	pdev->dma = entry;
	pdev->dma_count++;
	*dma = entry->dma;
	return entry->cpu;
fail:
	gu_free(entry);
	gu_device_fail(pdev);
	return NULL;
}

void dma_free_coherent(struct device *dev, size_t size, void *cpu, dma_addr_t dma)
{
	struct pci_dev *pdev;
	struct gu_uefi_dma **link;
	struct gu_uefi_dma *entry;
	UINTN pages;

	if (!dev || !dev->pdev || !cpu)
		return;
	pdev = dev->pdev;
	pages = (size + 4095) / 4096;
	link = &pdev->dma;
	while (*link && ((*link)->cpu != cpu || (*link)->dma != dma))
		link = &(*link)->next;
	if (!*link) {
		gu_device_fail(pdev);
		return;
	}
	entry = *link;
	if (pdev->retained || entry->pages != pages) {
		gu_device_retain(pdev);
		return;
	}
	if (entry->mapped &&
	    EFI_ERROR(pdev->pci->Unmap(pdev->pci, entry->mapping))) {
		gu_device_retain(pdev);
		return;
	}
	if (EFI_ERROR(pdev->pci->FreeBuffer(pdev->pci, entry->pages, entry->cpu))) {
		gu_device_retain(pdev);
		return;
	}
	*link = entry->next;
	gu_free(entry);
	if (pdev->dma_count)
		pdev->dma_count--;
}

int dma_set_mask(struct device *dev, u64 mask)
{
	if (!dev || !dev->dma_mask)
		return -EINVAL;
	*dev->dma_mask = mask;
	return 0;
}

int dma_set_coherent_mask(struct device *dev, u64 mask)
{
	if (!dev)
		return -EINVAL;
	dev->coherent_dma_mask = mask;
	return 0;
}

void dma_wmb(void)
{
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	for (size_t i = 0; i < GU_MAX_DEVICES; i++)
		if (gu_devices[i] && gu_devices[i]->pci && gu_devices[i]->pci->Flush &&
		    EFI_ERROR(gu_devices[i]->pci->Flush(gu_devices[i]->pci)))
			gu_device_fail(gu_devices[i]);
}

void *kzalloc(size_t size, gfp_t flags)
{
	(void)flags;
	return gu_alloc(size);
}

void *kvmalloc(size_t size, gfp_t flags)
{
	(void)flags;
	return gu_alloc(size);
}

void *kvcalloc(size_t count, size_t size, gfp_t flags)
{
	(void)flags;
	if (size && count > (size_t)-1 / size)
		return NULL;
	return gu_alloc(count * size);
}

int request_firmware(const struct firmware **out, const char *name, struct device *dev)
{
	struct firmware *firmware;
	EFI_STATUS status;

	(void)dev;
	if (!out || !name)
		return -EINVAL;
	*out = NULL;
	firmware = gu_alloc(sizeof(*firmware));
	if (!firmware)
		return -ENOMEM;
	status = gu_load_file(name, (const void **)&firmware->data, &firmware->size);
	if (EFI_ERROR(status)) {
		gu_free(firmware);
		return status == EFI_NOT_FOUND ? -ENOENT : -EIO;
	}
	*out = firmware;
	return 0;
}

void release_firmware(const struct firmware *firmware)
{
	if (!firmware)
		return;
	gu_release_file(firmware->data);
	gu_free((void *)firmware);
}

void __module_get(void *module)
{
	(void)module;
	gu_module_held = true;
}

static EFI_STATUS config_read(struct pci_dev *pdev, EFI_PCI_IO_PROTOCOL_WIDTH width,
			      UINT32 offset, void *value)
{
	UINT32 bytes = 1u << width;

	if (!pdev || !pdev->pci || !pdev->pci->Pci.Read || width > EfiPciIoWidthUint32 ||
	    offset > 0x1000 - bytes)
		return EFI_INVALID_PARAMETER;
	return pdev->pci->Pci.Read(pdev->pci, width, offset, 1, value);
}

static EFI_STATUS config_write(struct pci_dev *pdev, EFI_PCI_IO_PROTOCOL_WIDTH width,
			       UINT32 offset, const void *value)
{
	UINT32 bytes = 1u << width;

	if (!pdev || !pdev->pci || !pdev->pci->Pci.Write || width > EfiPciIoWidthUint32 ||
	    offset > 0x1000 - bytes)
		return EFI_INVALID_PARAMETER;
	return pdev->pci->Pci.Write(pdev->pci, width, offset, 1, (void *)value);
}

int pci_read_config_word(struct pci_dev *pdev, int offset, u16 *value)
{
	EFI_STATUS status = config_read(pdev, EfiPciIoWidthUint16, (UINT32)offset, value);
	if (EFI_ERROR(status))
		gu_device_fail(pdev);
	return EFI_ERROR(status) ? -EIO : 0;
}

int pci_read_config_dword(struct pci_dev *pdev, int offset, u32 *value)
{
	EFI_STATUS status = config_read(pdev, EfiPciIoWidthUint32, (UINT32)offset, value);
	if (EFI_ERROR(status))
		gu_device_fail(pdev);
	return EFI_ERROR(status) ? -EIO : 0;
}

int pci_write_config_word(struct pci_dev *pdev, int offset, u16 value)
{
	EFI_STATUS status = config_write(pdev, EfiPciIoWidthUint16, (UINT32)offset, &value);
	if (EFI_ERROR(status))
		gu_device_fail(pdev);
	return EFI_ERROR(status) ? -EIO : 0;
}

int pcie_capability_read_word(struct pci_dev *pdev, int offset, u16 *value)
{
	if (!pdev || !pdev->pcie_cap)
		return -EIO;
	return pci_read_config_word(pdev, pdev->pcie_cap + offset, value);
}

int pcie_capability_read_dword(struct pci_dev *pdev, int offset, u32 *value)
{
	if (!pdev || !pdev->pcie_cap)
		return -EIO;
	return pci_read_config_dword(pdev, pdev->pcie_cap + offset, value);
}

int pci_is_pcie(struct pci_dev *pdev)
{
	return pdev && pdev->pcie_cap;
}

int pci_select_bars(struct pci_dev *pdev, int type)
{
	(void)type;
	return pdev && pdev->bar_size ? 1 : 0;
}

int pci_request_region(struct pci_dev *pdev, int bar, const char *name)
{
	(void)name;
	if (!pdev || bar || !pdev->owned || pdev->fault)
		return -EBUSY;
	pdev->region = true;
	return 0;
}

void pci_release_region(struct pci_dev *pdev, int bar)
{
	if (pdev && !bar)
		pdev->region = false;
}

int aperture_remove_conflicting_pci_devices(struct pci_dev *pdev, const char *name)
{
	(void)pdev;
	(void)name;
	return 0;
}

int remove_conflicting_pci_framebuffers(struct pci_dev *pdev, const char *name)
{
	return aperture_remove_conflicting_pci_devices(pdev, name);
}

int pci_enable_device_mem(struct pci_dev *pdev)
{
	u16 command;

	if (!pdev || pdev->fault)
		return -ENODEV;
	if (pci_read_config_word(pdev, PCI_COMMAND, &command))
		return -EIO;
	if (command == 0xffff)
		return -ENODEV;
	command |= PCI_COMMAND_MEMORY;
	if (pci_write_config_word(pdev, PCI_COMMAND, command) ||
	    pci_read_config_word(pdev, PCI_COMMAND, &command) ||
	    !(command & PCI_COMMAND_MEMORY))
		return -EIO;
	pdev->enabled = true;
	return 0;
}

void pci_disable_device(struct pci_dev *pdev)
{
	u16 command;

	if (!pdev || pci_read_config_word(pdev, PCI_COMMAND, &command) || command == 0xffff)
		return;
	command &= (u16)~(PCI_COMMAND_IO | PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER);
	if (pci_write_config_word(pdev, PCI_COMMAND, command))
		return;
	pdev->enabled = false;
}

resource_size_t pci_resource_len(struct pci_dev *pdev, int bar)
{
	return pdev && !bar ? pdev->bar_size : 0;
}

void *pci_iomap(struct pci_dev *pdev, int bar, unsigned long size)
{
	(void)size;
	if (!pdev || bar || !pdev->owned || pdev->fault || !pdev->bar_size)
		return NULL;
	pdev->bar_mapped = true;
	return (void *)(UINTN)pdev->mmio_base;
}

void pci_iounmap(struct pci_dev *pdev, void *address)
{
	(void)address;
	if (pdev)
		pdev->bar_mapped = false;
}

int pci_save_state(struct pci_dev *pdev)
{
	u16 word;
	u8 line;
	u32 dword;
	int i;

	if (!pdev || pdev->fault || !pdev->pcie_cap)
		return -EIO;
	if (pci_read_config_word(pdev, PCI_COMMAND, &pdev->saved_command))
		return -EIO;
	for (i = 0; i < 6; i++)
		if (pci_read_config_dword(pdev, PCI_BASE_ADDRESS_0 + i * 4,
					  &pdev->saved_bars[i]))
			return -EIO;
	if (pci_read_config_dword(pdev, PCI_ROM_ADDRESS, &pdev->saved_rom))
		return -EIO;
	if (pci_read_config_word(pdev, PCI_CACHE_LINE_SIZE, &pdev->saved_cache_latency))
		return -EIO;
	if (EFI_ERROR(config_read(pdev, EfiPciIoWidthUint8, PCI_INTERRUPT_LINE, &line)))
		return -EIO;
	pdev->saved_interrupt_line = line;
	if (pcie_capability_read_word(pdev, PCI_EXP_DEVCTL, &pdev->saved_devctl))
		return -EIO;
	if (pcie_capability_read_dword(pdev, PCI_EXP_DEVCAP, &dword) ||
	    ((dword & 0xf) >= 2 &&
	     pcie_capability_read_word(pdev, PCI_EXP_DEVCTL2, &pdev->saved_devctl2)))
		return -EIO;
	if (pcie_capability_read_word(pdev, PCI_EXP_DEVSTA, &word) || word == 0xffff)
		return -EIO;
	pdev->saved = true;
	return 0;
}

void pci_restore_state(struct pci_dev *pdev)
{
	u16 command;
	int i;

	if (!pdev || !pdev->saved) {
		gu_device_fail(pdev);
		return;
	}
	if (pci_read_config_word(pdev, PCI_COMMAND, &command) || command == 0xffff) {
		gu_device_fail(pdev);
		return;
	}
	command &= (u16)~(PCI_COMMAND_IO | PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER);
	if (pci_write_config_word(pdev, PCI_COMMAND, command))
		return;
	for (i = 5; i >= 0; i--)
		if (EFI_ERROR(config_write(pdev, EfiPciIoWidthUint32,
					   PCI_BASE_ADDRESS_0 + i * 4, &pdev->saved_bars[i])))
			goto fail;
	{
		u32 rom = pdev->saved_rom & ~1u;
		if (EFI_ERROR(config_write(pdev, EfiPciIoWidthUint32, PCI_ROM_ADDRESS, &rom)))
			goto fail;
	}
	if (EFI_ERROR(config_write(pdev, EfiPciIoWidthUint16, PCI_CACHE_LINE_SIZE,
				   &pdev->saved_cache_latency)) ||
	    EFI_ERROR(config_write(pdev, EfiPciIoWidthUint8, PCI_INTERRUPT_LINE,
				   &pdev->saved_interrupt_line)) ||
	    EFI_ERROR(config_write(pdev, EfiPciIoWidthUint16,
				   pdev->pcie_cap + PCI_EXP_DEVCTL, &pdev->saved_devctl)))
		goto fail;
	if (pdev->saved_devctl2 &&
	    EFI_ERROR(config_write(pdev, EfiPciIoWidthUint16,
				   pdev->pcie_cap + PCI_EXP_DEVCTL2, &pdev->saved_devctl2)))
		goto fail;
	command = pdev->saved_command & ~(u16)PCI_COMMAND_MASTER;
	if (pci_write_config_word(pdev, PCI_COMMAND, command))
		return;
	for (i = 0; i < 6; i++) {
		u32 bar;
		if (pci_read_config_dword(pdev, PCI_BASE_ADDRESS_0 + i * 4, &bar) ||
		    bar != pdev->saved_bars[i])
			goto fail;
	}
	pdev->saved = false;
	return;
fail:
	gu_device_fail(pdev);
}

void pci_set_master(struct pci_dev *pdev)
{
	u16 command;

	if (!pdev || pci_read_config_word(pdev, PCI_COMMAND, &command) || command == 0xffff ||
	    !(command & PCI_COMMAND_MEMORY)) {
		gu_device_fail(pdev);
		return;
	}
	if (!(command & PCI_COMMAND_MASTER)) {
		command |= PCI_COMMAND_MASTER;
		if (pci_write_config_word(pdev, PCI_COMMAND, command) ||
		    pci_read_config_word(pdev, PCI_COMMAND, &command) ||
		    !(command & PCI_COMMAND_MASTER)) {
			gu_device_fail(pdev);
			return;
		}
	}
}

void pci_clear_master(struct pci_dev *pdev)
{
	u16 command;

	if (!pdev || pci_read_config_word(pdev, PCI_COMMAND, &command) || command == 0xffff) {
		gu_device_fail(pdev);
		return;
	}
	if (command & PCI_COMMAND_MASTER) {
		command &= ~(u16)PCI_COMMAND_MASTER;
		if (pci_write_config_word(pdev, PCI_COMMAND, command) ||
		    pci_read_config_word(pdev, PCI_COMMAND, &command) ||
		    (command & PCI_COMMAND_MASTER))
			gu_device_fail(pdev);
	}
}

int pcie_flr(struct pci_dev *pdev)
{
	u32 capability;
	u16 control, pending, identity;
	u64 deadline;
	EFI_STATUS status;

	if (!pdev || !pdev->pcie_cap || pdev->flr_done)
		return -EOPNOTSUPP;
	if (pcie_capability_read_dword(pdev, PCI_EXP_DEVCAP, &capability) ||
	    !(capability & PCI_EXP_DEVCAP_FLR) ||
	    pci_read_config_word(pdev, PCI_COMMAND, &control) || control == 0xffff ||
	    (control & PCI_COMMAND_MASTER))
		return -EOPNOTSUPP;
	deadline = gu_time_us() + 1000000;
	for (;;) {
		if (pcie_capability_read_word(pdev, PCI_EXP_DEVSTA, &pending) || pending == 0xffff)
			return -EIO;
		if (!(pending & PCI_EXP_DEVSTA_TRPND))
			break;
		if (gu_time_us() >= deadline)
			return -ETIMEDOUT;
		gu_stall(1000);
	}
	if (pcie_capability_read_word(pdev, PCI_EXP_DEVCTL, &control) ||
	    (control & PCI_EXP_DEVCTL_FLR))
		return -EIO;
	control |= PCI_EXP_DEVCTL_FLR;
	status = config_write(pdev, EfiPciIoWidthUint16,
			      pdev->pcie_cap + PCI_EXP_DEVCTL, &control);
	if (EFI_ERROR(status)) {
		gu_device_fail(pdev);
		return -EIO;
	}
	pdev->flr_done = true;
	gu_stall(100000);
	deadline = gu_time_us() + 1000000;
	for (;;) {
		identity = 0xffff;
		if (!pci_read_config_word(pdev, PCI_DEVICE_ID, &identity) &&
		    identity == pdev->device)
			return 0;
		if (gu_time_us() >= deadline)
			break;
		gu_stall(1000);
	}
	gu_device_fail(pdev);
	return -EIO;
}

struct pci_dev *pci_dev_get(struct pci_dev *pdev)
{
	if (pdev)
		pdev->refs++;
	return pdev;
}

void pci_dev_put(struct pci_dev *pdev)
{
	if (pdev && pdev->refs)
		pdev->refs--;
}
