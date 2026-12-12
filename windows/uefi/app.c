// SPDX-License-Identifier: GPL-2.0-only
#include "platform.h"
#include "../../kernel/gpu_unlock/device.h"
#include "../../kernel/gpu_unlock/firmware_610.h"
#include "../../kernel/gpu_unlock/recipes.h"
#include "../../kernel/gpu_unlock/unlock_610.h"

#ifndef GU_VERSION
#define GU_VERSION "unknown"
#endif

struct target_card {
	struct pci_dev pci;
	struct gu_device device;
	const struct gu_card *recipe;
	bool selected;
	bool prepared;
	bool unlocked;
};

static EFI_GUID PciIoGuid = EFI_PCI_IO_PROTOCOL_GUID;
static EFI_GUID DevicePathGuid = EFI_DEVICE_PATH_PROTOCOL_GUID;
static EFI_GUID SimpleFsGuid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
static const CHAR16 WindowsBootPath[] = L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi";
static struct target_card Cards[GU_MAX_DEVICES];
static unsigned int CardCount;

static EFI_STATUS config_read(struct pci_dev *pdev, EFI_PCI_IO_PROTOCOL_WIDTH width,
			      UINT32 offset, void *value)
{
	if (!pdev || !pdev->pci || !pdev->pci->Pci.Read)
		return EFI_DEVICE_ERROR;
	return pdev->pci->Pci.Read(pdev->pci, width, offset, 1, value);
}

static void format_bdf(char out[24], UINTN segment, UINTN bus, UINTN device, UINTN function)
{
	static const char digits[] = "0123456789abcdef";
	UINTN values[] = { segment, bus, device, function };
	unsigned int widths[] = { 4, 2, 2, 1 };
	unsigned int at = 0;

	for (unsigned int part = 0; part < 4; part++) {
		for (int shift = (widths[part] - 1) * 4; shift >= 0; shift -= 4)
			out[at++] = digits[(values[part] >> shift) & 0xf];
		out[at++] = part == 0 ? ':' : part == 1 ? ':' : part == 2 ? '.' : 0;
	}
}

static int find_capability(struct pci_dev *pdev, u8 wanted)
{
	u16 status;
	u8 capability, next;
	unsigned int hops;

	if (config_read(pdev, EfiPciIoWidthUint16, PCI_STATUS, &status) ||
	    !(status & PCI_STATUS_CAP_LIST) ||
	    config_read(pdev, EfiPciIoWidthUint8, PCI_CAPABILITY_LIST, &next))
		return 0;
	next &= 0xfc;
	for (hops = 0; hops < 64 && next >= 0x40; hops++) {
		if (config_read(pdev, EfiPciIoWidthUint8, next, &capability))
			return 0;
		if (capability == wanted)
			return next;
		if (config_read(pdev, EfiPciIoWidthUint8, next + 1, &next))
			return 0;
		next &= 0xfc;
	}
	return 0;
}

static EFI_STATUS read_bar0(struct pci_dev *pdev)
{
	EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR *resources = NULL;
	EFI_STATUS status;

	if (!pdev->pci->GetBarAttributes)
		return EFI_UNSUPPORTED;
	status = pdev->pci->GetBarAttributes(pdev->pci, 0, NULL, (void **)&resources);
	if (EFI_ERROR(status) || !resources)
		return EFI_ERROR(status) ? status : EFI_NOT_FOUND;
	if (resources->Desc != ACPI_ADDRESS_SPACE_DESCRIPTOR ||
	    resources->Len != sizeof(*resources) - 3 || resources->ResType != 0 ||
	    !resources->AddrLen || resources->AddrLen > 0xffffffffull) {
		GuPlatform.bs->FreePool(resources);
		return EFI_UNSUPPORTED;
	}
	pdev->bar_base = resources->AddrRangeMin;
	pdev->bar_size = resources->AddrLen;
	GuPlatform.bs->FreePool(resources);
	return EFI_SUCCESS;
}

static EFI_STATUS init_card(struct target_card *card, EFI_HANDLE handle,
			    EFI_PCI_IO_PROTOCOL *pci)
{
	struct pci_dev *pdev = &card->pci;
	u32 identity = 0;
	u16 pmcsr = 0;
	EFI_STATUS status;

	memset(card, 0, sizeof(*card));
	pdev->handle = handle;
	pdev->pci = pci;
	pdev->refs = 1;
	pdev->dma_mask = ~0ull;
	pdev->dev.dma_mask = &pdev->dma_mask;
	pdev->dev.coherent_dma_mask = ~0ull;
	pdev->dev.pdev = pdev;
	status = pci->GetLocation(pci, &pdev->segment, &pdev->bus,
					&pdev->device_number, &pdev->function);
	if (EFI_ERROR(status))
		return status;
	format_bdf(pdev->name, pdev->segment, pdev->bus,
		   pdev->device_number, pdev->function);
	status = config_read(pdev, EfiPciIoWidthUint32, PCI_VENDOR_ID, &identity);
	if (EFI_ERROR(status))
		return status;
	pdev->vendor = (u16)identity;
	pdev->device = (u16)(identity >> 16);
	card->recipe = gu_card_find(pdev->device);
	pdev->pm_cap = find_capability(pdev, PCI_CAP_ID_PM);
	pdev->pcie_cap = find_capability(pdev, PCI_CAP_ID_EXP);
	if (pdev->pm_cap &&
	    config_read(pdev, EfiPciIoWidthUint16, pdev->pm_cap + PCI_PM_CTRL, &pmcsr))
		pmcsr = PCI_D0;
	pdev->current_state = pmcsr & PCI_PM_CTRL_STATE_MASK;
	status = read_bar0(pdev);
	if (EFI_ERROR(status))
		return status;
	card->device.pdev = pdev;
	card->device.recipe = card->recipe;
	return EFI_SUCCESS;
}

static bool target_matches(const struct pci_dev *pdev)
{
	if (GuPlatform.all_targets)
		return true;
	for (unsigned int i = 0; i < GuPlatform.target_count; i++) {
		const struct gu_target *target = &GuPlatform.targets[i];
		if (pdev->segment == target->segment && pdev->bus == target->bus &&
		    pdev->device_number == target->device && pdev->function == target->function)
			return true;
	}
	return false;
}

static void report_unmatched(void)
{
	for (unsigned int i = 0; i < GuPlatform.target_count; i++) {
		const struct gu_target *target = &GuPlatform.targets[i];
		bool found = false;
		for (unsigned int j = 0; j < CardCount; j++) {
			const struct pci_dev *pdev = &Cards[j].pci;
			if (pdev->segment == target->segment && pdev->bus == target->bus &&
			    pdev->device_number == target->device && pdev->function == target->function)
				found = true;
		}
		if (!found)
			gu_log("gpu-unlock: no supported card at %04x:%02x:%02x.%u\n",
			       (unsigned int)target->segment, (unsigned int)target->bus,
			       (unsigned int)target->device, (unsigned int)target->function);
	}
}

static EFI_STATUS claim_card(struct target_card *card)
{
	struct pci_dev *pdev = &card->pci;
	EFI_PCI_IO_PROTOCOL *pci = NULL;
	EFI_STATUS status;

	/* UEFI's PCI bus driver owns the PCI I/O protocol; a GOP/VBIOS driver may
	 * own the device handle. Disconnect it before claiming the card exclusively. */
	status = GuPlatform.bs->DisconnectController(pdev->handle, NULL, NULL);
	if (EFI_ERROR(status) && status != EFI_NOT_FOUND)
		gu_log("gpu-unlock: %s driver disconnect status=%#llx\n",
		       pdev->name, (unsigned long long)status);
	status = GuPlatform.bs->OpenProtocol(pdev->handle, &PciIoGuid, (void **)&pci,
					 GuPlatform.image, NULL, EFI_OPEN_PROTOCOL_EXCLUSIVE);
	if (EFI_ERROR(status) || !pci) {
		gu_log("gpu-unlock: %s exclusive PCI claim failed status=%#llx\n",
		       pdev->name, (unsigned long long)status);
		return status;
	}
	pdev->pci = pci;
	pdev->owned = true;
	return EFI_SUCCESS;
}

static void release_card(struct target_card *card)
{
	struct pci_dev *pdev = &card->pci;

	if (pdev->owned) {
		GuPlatform.bs->CloseProtocol(pdev->handle, &PciIoGuid,
					 GuPlatform.image, NULL);
		pdev->owned = false;
	}
}

static EFI_STATUS esc_window(void)
{
	if (!GuPlatform.system->ConIn || !GuPlatform.system->ConIn->ReadKeyStroke)
		return EFI_UNSUPPORTED;
	gu_log("gpu-unlock: press Esc within five seconds to cancel\n");
	GuPlatform.system->ConIn->Reset(GuPlatform.system->ConIn, FALSE);
	for (unsigned int i = 0; i < 50; i++) {
		EFI_INPUT_KEY key;
		EFI_STATUS status = GuPlatform.system->ConIn->ReadKeyStroke(
			GuPlatform.system->ConIn, &key);
		if (!EFI_ERROR(status) && (key.ScanCode == 0x17 || key.UnicodeChar == 27))
			return EFI_ABORTED;
		gu_stall(100000);
	}
	return EFI_SUCCESS;
}

static UINTN device_path_size(const EFI_DEVICE_PATH_PROTOCOL *path)
{
	UINTN total = 0;

	for (unsigned int nodes = 0; nodes < 1024 && total < 65536; nodes++) {
		UINTN length = path->Length[0] | ((UINTN)path->Length[1] << 8);
		bool end = path->Type == END_DEVICE_PATH_TYPE &&
			path->SubType == END_ENTIRE_DEVICE_PATH_SUBTYPE;
		if (length < 4)
			return 0;
		total += length;
		if (end)
			return total;
		path = (const EFI_DEVICE_PATH_PROTOCOL *)((const u8 *)path + length);
	}
	return 0;
}

static EFI_DEVICE_PATH_PROTOCOL *windows_device_path(EFI_DEVICE_PATH_PROTOCOL *volume_path)
{
	EFI_DEVICE_PATH_PROTOCOL *combined;
	EFI_DEVICE_PATH_PROTOCOL *file_node;
	EFI_DEVICE_PATH_PROTOCOL *end_node;
	UINTN whole = device_path_size(volume_path);
	UINTN base, file_length = 4 + sizeof(WindowsBootPath);
	UINTN total;

	if (!whole || whole < 4)
		return NULL;
	base = whole - 4;
	total = base + file_length + 4;
	combined = gu_alloc(total);
	if (!combined)
		return NULL;
	memcpy(combined, volume_path, base);
	file_node = (EFI_DEVICE_PATH_PROTOCOL *)((u8 *)combined + base);
	file_node->Type = MEDIA_DEVICE_PATH;
	file_node->SubType = MEDIA_FILEPATH_DP;
	file_node->Length[0] = (UINT8)file_length;
	file_node->Length[1] = (UINT8)(file_length >> 8);
	memcpy(file_node + 1, WindowsBootPath, sizeof(WindowsBootPath));
	end_node = (EFI_DEVICE_PATH_PROTOCOL *)((u8 *)file_node + file_length);
	end_node->Type = END_DEVICE_PATH_TYPE;
	end_node->SubType = END_ENTIRE_DEVICE_PATH_SUBTYPE;
	end_node->Length[0] = 4;
	end_node->Length[1] = 0;
	return combined;
}

static bool windows_boot_present(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs)
{
	EFI_FILE_PROTOCOL *root = NULL;
	EFI_FILE_PROTOCOL *file = NULL;
	bool present = false;

	if (!fs || !fs->OpenVolume || EFI_ERROR(fs->OpenVolume(fs, &root)) || !root)
		return false;
	if (!EFI_ERROR(root->Open(root, &file, WindowsBootPath, EFI_FILE_MODE_READ, 0)) && file) {
		file->Close(file);
		present = true;
	}
	root->Close(root);
	return present;
}

static EFI_STATUS chainload_windows(void)
{
	EFI_HANDLE *handles = NULL;
	UINTN count = 0;
	EFI_STATUS status, result = EFI_NOT_FOUND;

	if (!GuPlatform.bs->LoadImage || !GuPlatform.bs->StartImage)
		return EFI_UNSUPPORTED;
	status = GuPlatform.bs->LocateHandleBuffer(ByProtocol, &SimpleFsGuid, NULL,
						 &count, &handles);
	if (EFI_ERROR(status))
		return status;
	for (UINTN i = 0; i < count; i++) {
		EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
		EFI_DEVICE_PATH_PROTOCOL *volume_path = NULL, *file_path = NULL;
		EFI_HANDLE child = NULL;
		UINTN exit_size = 0;
		CHAR16 *exit_data = NULL;

		status = GuPlatform.bs->HandleProtocol(handles[i], &SimpleFsGuid, (void **)&fs);
		if (EFI_ERROR(status) || !windows_boot_present(fs))
			continue;
		status = GuPlatform.bs->HandleProtocol(handles[i], &DevicePathGuid, (void **)&volume_path);
		if (EFI_ERROR(status))
			continue;
		file_path = windows_device_path(volume_path);
		if (!file_path) {
			result = EFI_OUT_OF_RESOURCES;
			continue;
		}
		status = GuPlatform.bs->LoadImage(FALSE, GuPlatform.image, file_path,
						  NULL, 0, &child);
		gu_free(file_path);
		if (EFI_ERROR(status)) {
			result = status;
			continue;
		}
		gu_log("gpu-unlock: starting Windows boot manager\n");
		status = GuPlatform.bs->StartImage(child, &exit_size, &exit_data);
		gu_log("gpu-unlock: Windows boot manager returned status=%#llx\n",
		       (unsigned long long)status);
		result = status;
		break;
	}
	if (handles)
		GuPlatform.bs->FreePool(handles);
	return result;
}

static void retain_and_halt(void)
{
	gu_log("gpu-unlock: retained firmware-visible resources; power off, do not continue\n");
	for (;;)
		gu_stall(1000000);
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *system)
{
	struct gpu_unlock_610_shared shared = { };
	EFI_HANDLE *handles = NULL;
	UINTN count = 0;
	EFI_STATUS status;
	unsigned int claimed = 0, unlocked = 0, selected = 0;
	int result = 0;

	if (!system || !system->BootServices || !system->ConOut)
		return EFI_INVALID_PARAMETER;
	status = gu_open_storage(image, system);
	if (EFI_ERROR(status))
		return status;
	gu_log("gpu-unlock UEFI %s: pre-Windows Ampere/Ada/Turing unlock\n", GU_VERSION);
	status = GuPlatform.bs->SetWatchdogTimer(0, 0, 0, NULL);
	if (EFI_ERROR(status))
		goto out;
	status = gu_read_targets();
	if (EFI_ERROR(status)) {
		gu_log("gpu-unlock: TARGETS.TXT missing or invalid; expected 'all' or BDF list\n");
		goto out;
	}
	status = GuPlatform.bs->LocateHandleBuffer(ByProtocol, &PciIoGuid, NULL,
						 &count, &handles);
	if (EFI_ERROR(status) || !handles || !count) {
		status = EFI_ERROR(status) ? status : EFI_NOT_FOUND;
		goto out;
	}
	for (UINTN i = 0; i < count && CardCount < GU_MAX_DEVICES; i++) {
		EFI_PCI_IO_PROTOCOL *pci = NULL;
		u32 identity = 0;

		status = GuPlatform.bs->HandleProtocol(handles[i], &PciIoGuid, (void **)&pci);
		if (EFI_ERROR(status) || !pci)
			continue;
		status = pci->Pci.Read(pci, EfiPciIoWidthUint32, PCI_VENDOR_ID, 1, &identity);
		if (EFI_ERROR(status) || (u16)identity != 0x10de)
			continue;
		status = init_card(&Cards[CardCount], handles[i], pci);
		if (EFI_ERROR(status)) {
			gu_log("gpu-unlock: NVIDIA PCI device init failed status=%#llx\n",
			       (unsigned long long)status);
			continue;
		}
		if (!Cards[CardCount].recipe) {
			gu_log("gpu-unlock: %s unsupported NVIDIA device %#x\n",
			       Cards[CardCount].pci.name, Cards[CardCount].pci.device);
			continue;
		}
		if (target_matches(&Cards[CardCount].pci)) {
			if (gu_register_device(&Cards[CardCount].pci)) {
				gu_log("gpu-unlock: %s device registration failed\n",
				       Cards[CardCount].pci.name);
				continue;
			}
			Cards[CardCount].selected = true;
			selected++;
			gu_log("gpu-unlock: %s selected family=%s device=%#x\n",
			       Cards[CardCount].pci.name, Cards[CardCount].recipe->family->name,
			       Cards[CardCount].pci.device);
		}
		CardCount++;
	}
	if (handles)
		GuPlatform.bs->FreePool(handles);
	if (!GuPlatform.all_targets)
		report_unmatched();
	if (!selected) {
		status = EFI_NOT_FOUND;
		goto out;
	}
	status = esc_window();
	if (status == EFI_UNSUPPORTED)
		status = EFI_SUCCESS;
	if (EFI_ERROR(status))
		goto out;
	for (unsigned int i = 0; i < CardCount; i++) {
		if (!Cards[i].selected)
			continue;
		result = gpu_unlock_610_load_shared(&Cards[i].device, &shared);
		Cards[i].prepared = !result;
		if (result)
			gu_log("gpu-unlock: %s firmware preparation failed error=%d\n",
			       Cards[i].pci.name, result);
	}
	for (unsigned int i = 0; i < CardCount; i++) {
		if (!Cards[i].selected || !Cards[i].prepared)
			continue;
		status = claim_card(&Cards[i]);
		if (!EFI_ERROR(status))
			claimed++;
	}
	if (!claimed) {
		status = EFI_ACCESS_DENIED;
		goto out;
	}
	for (unsigned int i = 0; i < CardCount; i++) {
		if (!Cards[i].selected || !Cards[i].prepared)
			continue;
		result = gpu_unlock_610_unlock(&Cards[i].device, &shared, false);
		Cards[i].unlocked = !result;
		if (result)
			gu_log("gpu-unlock: %s unlock failed error=%d\n", Cards[i].pci.name, result);
		else
			unlocked++;
		if (gu_module_retained() || Cards[i].pci.retained)
			retain_and_halt();
	}
	gpu_unlock_610_release_shared(&shared);
	gu_log("gpu-unlock: selected=%u claimed=%u unlocked=%u\n",
	       selected, claimed, unlocked);
	status = unlocked ? EFI_SUCCESS : EFI_DEVICE_ERROR;
out:
	for (unsigned int i = 0; i < CardCount; i++)
		release_card(&Cards[i]);
	gu_log("gpu-unlock: exit status=%#llx\n", (unsigned long long)status);
	{
		EFI_STATUS boot_status = chainload_windows();
		if (EFI_ERROR(boot_status)) {
			gu_log("gpu-unlock: direct Windows handoff unavailable status=%#llx\n",
			       (unsigned long long)boot_status);
			if (!EFI_ERROR(status))
				status = boot_status;
		}
	}
	gu_close_storage();
	return status;
}
