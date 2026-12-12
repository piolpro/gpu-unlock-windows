/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GPU_UNLOCK_UEFI_PLATFORM_H
#define GPU_UNLOCK_UEFI_PLATFORM_H

#include "compat.h"
#include "uefi.h"

#define GU_MAX_DEVICES 16
#define GU_MAX_TARGETS 32

struct gu_target {
	UINTN segment, bus, device, function;
};

struct gu_platform {
	EFI_SYSTEM_TABLE *system;
	EFI_BOOT_SERVICES *bs;
	EFI_HANDLE image;
	EFI_FILE_PROTOCOL *root;
	EFI_FILE_PROTOCOL *directory;
	EFI_FILE_PROTOCOL *report;
	bool storage_open;
	bool all_targets;
	unsigned int target_count;
	struct gu_target targets[GU_MAX_TARGETS];
};

extern struct gu_platform GuPlatform;

EFI_STATUS gu_open_storage(EFI_HANDLE image, EFI_SYSTEM_TABLE *system);
void gu_close_storage(void);
EFI_STATUS gu_read_targets(void);
EFI_STATUS gu_write_report(const char *text);
void gu_console_text(const char *text);
void gu_log(const char *format, ...);
void *gu_alloc(size_t size);
void gu_free(void *memory);
EFI_STATUS gu_load_file(const char *name, const void **data, size_t *size);
void gu_release_file(const void *data);
void gu_stall(UINTN microseconds);
u64 gu_time_us(void);
bool gu_device_fault(const struct pci_dev *pdev);
void gu_device_fail(struct pci_dev *pdev);
bool gu_device_retained(const struct pci_dev *pdev);
void gu_device_retain(struct pci_dev *pdev);
int gu_register_device(struct pci_dev *pdev);
bool gu_module_retained(void);

#endif
