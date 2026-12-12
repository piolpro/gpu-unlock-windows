// SPDX-License-Identifier: GPL-2.0-only
#include "platform.h"

struct gu_platform GuPlatform;
static EFI_GUID LoadedImageGuid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
static EFI_GUID SimpleFsGuid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
static EFI_GUID FileInfoGuid = EFI_FILE_INFO_ID;
static UINT64 gu_ticks;

static void put_char(char *buffer, size_t capacity, size_t *used, char value)
{
	if (*used + 1 < capacity)
		buffer[*used] = value;
	(*used)++;
}

static size_t format_args(char *buffer, size_t capacity, const char *format, va_list args)
{
	size_t used = 0;

	if (!format || (capacity && !buffer))
		return (size_t)-1;
	while (*format) {
		if (*format != '%') {
			put_char(buffer, capacity, &used, *format++);
			continue;
		}
		format++;
		bool alternate = false, zero = false;
		unsigned int width = 0, length = 0, base = 10;
		bool negative = false;
		while (*format == '#' || *format == '0') {
			if (*format++ == '#')
				alternate = true;
			else
				zero = true;
		}
		while (*format >= '0' && *format <= '9') {
			width = width * 10 + (unsigned int)(*format++ - '0');
			if (width > 128)
				goto invalid;
		}
		if (*format == 'l') {
			length = 1;
			format++;
			if (*format == 'l') {
				length = 2;
				format++;
			}
		} else if (*format == 'z') {
			length = 3;
			format++;
		}
		char kind = *format;
		if (!kind)
			goto invalid;
		format++;
		if (kind == 's') {
			const char *text = va_arg(args, const char *);
			if (length || alternate || zero || width)
				goto invalid;
			if (!text)
				text = "(null)";
			while (*text)
				put_char(buffer, capacity, &used, *text++);
			continue;
		}
		if (kind == 'c' || kind == '%') {
			if (length || alternate || zero || width)
				goto invalid;
			put_char(buffer, capacity, &used,
				 kind == '%' ? '%' : (char)va_arg(args, int));
			continue;
		}
		u64 value;
		if (kind == 'd' || kind == 'i') {
			s64 signed_value;
			if (length == 2)
				signed_value = va_arg(args, long long);
			else if (length == 1)
				signed_value = va_arg(args, long);
			else if (length == 3)
				signed_value = va_arg(args, ptrdiff_t);
			else
				signed_value = va_arg(args, int);
			negative = signed_value < 0;
			value = negative ? 0 - (u64)signed_value : (u64)signed_value;
		} else if (kind == 'u' || kind == 'x' || kind == 'X') {
			if (length == 2)
				value = va_arg(args, unsigned long long);
			else if (length == 1)
				value = va_arg(args, unsigned long);
			else if (length == 3)
				value = va_arg(args, size_t);
			else
				value = va_arg(args, unsigned int);
			if (kind != 'u')
				base = 16;
		} else {
			goto invalid;
		}
		char digits[32];
		unsigned int count = 0;
		const char *alphabet = kind == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
		do {
			digits[count++] = alphabet[value % base];
			value /= base;
		} while (value);
		/* Zero is exactly the single zero digit produced above. */
		unsigned int total = count + (negative ? 1 : 0) +
			(alternate && base == 16 && !(count == 1 && digits[0] == '0') ? 2 : 0);
		unsigned int pad = width > total ? width - total : 0;
		if (!zero)
			while (pad--)
				put_char(buffer, capacity, &used, ' ');
		if (negative)
			put_char(buffer, capacity, &used, '-');
		if (alternate && base == 16 && !(count == 1 && digits[0] == '0')) {
			put_char(buffer, capacity, &used, '0');
			put_char(buffer, capacity, &used, kind == 'X' ? 'X' : 'x');
		}
		if (zero)
			while (pad--)
				put_char(buffer, capacity, &used, '0');
		while (count)
			put_char(buffer, capacity, &used, digits[--count]);
	}
	if (capacity)
		buffer[used < capacity ? used : capacity - 1] = 0;
	return used;
invalid:
	if (capacity)
		buffer[0] = 0;
	return (size_t)-1;
}

void *memcpy(void *destination, const void *source, size_t size)
{
	volatile unsigned char *dest = destination;
	const volatile unsigned char *src = source;
	for (size_t i = 0; i < size; i++)
		dest[i] = src[i];
	return destination;
}

void *memset(void *destination, int value, size_t size)
{
	volatile unsigned char *dest = destination;
	for (size_t i = 0; i < size; i++)
		dest[i] = (unsigned char)value;
	return destination;
}

int memcmp(const void *left, const void *right, size_t size)
{
	const unsigned char *a = left, *b = right;
	for (size_t i = 0; i < size; i++)
		if (a[i] != b[i])
			return (int)a[i] - (int)b[i];
	return 0;
}

void *memchr(const void *source, int value, size_t size)
{
	const unsigned char *src = source;
	for (size_t i = 0; i < size; i++)
		if (src[i] == (unsigned char)value)
			return (void *)(src + i);
	return NULL;
}

int strcmp(const char *left, const char *right)
{
	const unsigned char *a = (const unsigned char *)left;
	const unsigned char *b = (const unsigned char *)right;
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return (int)*a - (int)*b;
}

int strncmp(const char *left, const char *right, size_t size)
{
	const unsigned char *a = (const unsigned char *)left;
	const unsigned char *b = (const unsigned char *)right;
	for (size_t i = 0; i < size; i++) {
		if (!a[i] || a[i] != b[i])
			return (int)a[i] - (int)b[i];
	}
	return 0;
}

size_t strlen(const char *text)
{
	size_t size = 0;
	while (text[size])
		size++;
	return size;
}

size_t strnlen(const char *text, size_t maximum)
{
	size_t size = 0;
	while (size < maximum && text[size])
		size++;
	return size;
}

char *strchrnul(const char *text, int value)
{
	while (*text && *text != value)
		text++;
	return (char *)text;
}

static int lower_ascii(int value)
{
	return value >= 'A' && value <= 'Z' ? value + 'a' - 'A' : value;
}

int strncasecmp(const char *left, const char *right, size_t size)
{
	for (size_t i = 0; i < size; i++) {
		int a = lower_ascii((unsigned char)left[i]);
		int b = lower_ascii((unsigned char)right[i]);
		if (!a || a != b)
			return a - b;
	}
	return 0;
}

void *gu_alloc(size_t size)
{
	void *memory = NULL;
	if (!size || !GuPlatform.bs ||
	    EFI_ERROR(GuPlatform.bs->AllocatePool(EfiBootServicesData, size, &memory)))
		return NULL;
	memset(memory, 0, size);
	return memory;
}

void gu_free(void *memory)
{
	if (memory && GuPlatform.bs)
		GuPlatform.bs->FreePool(memory);
}

void gu_stall(UINTN microseconds)
{
	GuPlatform.bs->Stall(microseconds);
	gu_ticks += microseconds;
}

u64 gu_time_us(void)
{
	return gu_ticks;
}

void gu_console_text(const char *text)
{
	if (!GuPlatform.system || !GuPlatform.system->ConOut ||
	    !GuPlatform.system->ConOut->OutputString || !text)
		return;
	while (*text) {
		CHAR16 line[160];
		UINTN count = 0;
		while (*text && count + 2 < sizeof(line) / sizeof(line[0])) {
			if (*text == '\n')
				line[count++] = '\r';
			line[count++] = (unsigned char)*text++;
		}
		line[count] = 0;
		if (EFI_ERROR(GuPlatform.system->ConOut->OutputString(GuPlatform.system->ConOut, line)))
			return;
	}
}

EFI_STATUS gu_write_report(const char *text)
{
	EFI_STATUS status;
	UINTN size;

	if (!GuPlatform.report || !text)
		return EFI_DEVICE_ERROR;
	size = strlen(text);
	status = GuPlatform.report->Write(GuPlatform.report, &size, text);
	if (!EFI_ERROR(status))
		status = GuPlatform.report->Flush(GuPlatform.report);
	return status;
}

void gu_log(const char *format, ...)
{
	char text[2048];
	va_list args;

	va_start(args, format);
	format_args(text, sizeof(text), format, args);
	va_end(args);
	gu_console_text(text);
	gu_write_report(text);
}

static EFI_STATUS open_child(EFI_FILE_PROTOCOL *parent, EFI_FILE_PROTOCOL **file,
			     const CHAR16 *name, UINT64 mode, UINT64 attributes)
{
	EFI_STATUS status;

	*file = NULL;
	if (!parent || !parent->Open)
		return EFI_DEVICE_ERROR;
	status = parent->Open(parent, file, name, mode, attributes);
	return status;
}

EFI_STATUS gu_open_storage(EFI_HANDLE image, EFI_SYSTEM_TABLE *system)
{
	EFI_LOADED_IMAGE_PROTOCOL *loaded = NULL;
	EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
	EFI_STATUS status;

	memset(&GuPlatform, 0, sizeof(GuPlatform));
	GuPlatform.system = system;
	GuPlatform.bs = system->BootServices;
	GuPlatform.image = image;
	if (!GuPlatform.bs || !GuPlatform.bs->HandleProtocol || !GuPlatform.bs->AllocatePool)
		return EFI_INVALID_PARAMETER;
	status = GuPlatform.bs->HandleProtocol(image, &LoadedImageGuid, (void **)&loaded);
	if (EFI_ERROR(status) || !loaded || !loaded->DeviceHandle)
		return status;
	status = GuPlatform.bs->HandleProtocol(loaded->DeviceHandle, &SimpleFsGuid, (void **)&fs);
	if (EFI_ERROR(status) || !fs || !fs->OpenVolume)
		return EFI_ERROR(status) ? status : EFI_NOT_FOUND;
	status = fs->OpenVolume(fs, &GuPlatform.root);
	if (EFI_ERROR(status))
		return status;
	status = open_child(GuPlatform.root, &GuPlatform.directory, L"GPU-UNLOCK",
			    EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
			    EFI_FILE_DIRECTORY);
	if (EFI_ERROR(status))
		return status;
	status = open_child(GuPlatform.directory, &GuPlatform.report, L"REPORT.TXT",
			    EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
	if (!EFI_ERROR(status) && GuPlatform.report)
		GuPlatform.report->Delete(GuPlatform.report);
	GuPlatform.report = NULL;
	status = open_child(GuPlatform.directory, &GuPlatform.report, L"REPORT.TXT",
			    EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
	if (EFI_ERROR(status))
		return status;
	GuPlatform.storage_open = true;
	return EFI_SUCCESS;
}

void gu_close_storage(void)
{
	EFI_FILE_PROTOCOL **files[] = {
		&GuPlatform.report, &GuPlatform.directory, &GuPlatform.root,
	};

	for (size_t i = 0; i < ARRAY_SIZE(files); i++) {
		EFI_FILE_PROTOCOL *file = *files[i];
		*files[i] = NULL;
		if (file)
			file->Close(file);
	}
	GuPlatform.storage_open = false;
}

static bool ascii_char(char *out, const unsigned char *data, size_t size, size_t index)
{
	unsigned char value = data[index];
	if (index + 1 < size && data[index + 1] == 0) {
		/* UTF-16LE text is accepted without requiring a conversion table. */
		*out = value ? (char)value : ' ';
		return true;
	}
	*out = (char)value;
	return false;
}

static int hex_value(int value)
{
	if (value >= '0' && value <= '9')
		return value - '0';
	value = lower_ascii(value);
	if (value >= 'a' && value <= 'f')
		return value + 10 - 'a';
	return -1;
}

static bool parse_bdf(const char *token, size_t size, struct gu_target *target)
{
	UINTN parts[4] = { 0, 0, 0, 0 };
	size_t part = 0, i;

	for (i = 0; i < size; i++) {
		int digit = hex_value(token[i]);
		if (digit >= 0) {
			if (parts[part] > (UINTN)-1 / 16)
				return false;
			parts[part] = parts[part] * 16 + (UINTN)digit;
			continue;
		}
		if (part == 0 && token[i] == ':') {
			part = 1;
		} else if (part == 1 && token[i] == ':') {
			part = 2;
		} else if (part == 2 && token[i] == '.') {
			part = 3;
		} else {
			return false;
		}
	}
	if (part != 3 || parts[0] > 0xffff || parts[1] > 0xff || parts[2] > 0x1f || parts[3] > 7)
		return false;
	target->segment = parts[0];
	target->bus = parts[1];
	target->device = parts[2];
	target->function = parts[3];
	return true;
}

EFI_STATUS gu_read_targets(void)
{
	EFI_FILE_PROTOCOL *file = NULL;
	unsigned char bytes[4096];
	char text[4096];
	UINTN size = sizeof(bytes);
	EFI_STATUS status;

	status = open_child(GuPlatform.directory, &file, L"TARGETS.TXT", EFI_FILE_MODE_READ, 0);
	if (EFI_ERROR(status))
		return status;
	status = file->Read(file, &size, bytes);
	if (!EFI_ERROR(status) && size == sizeof(bytes))
		status = EFI_BUFFER_TOO_SMALL;
	if (!EFI_ERROR(status)) {
		size_t out = 0;
		size_t first = 0;
		if (size >= 2 && bytes[0] == 0xff && bytes[1] == 0xfe)
			first = 2;
		else if (size >= 3 && bytes[0] == 0xef && bytes[1] == 0xbb && bytes[2] == 0xbf)
			first = 3;
		for (size_t i = first; i < size; i++) {
			char value;
			if (ascii_char(&value, bytes, size, i))
				i++;
			text[out++] = value;
		}
		size = out;
	}
	file->Close(file);
	if (EFI_ERROR(status))
		return status;
	text[size < sizeof(text) ? size : sizeof(text) - 1] = 0;

	size_t i = 0;
	while (i < size) {
		size_t start;
		while (i < size && (text[i] <= ' ' || text[i] == ',' || text[i] == ';' || text[i] == '#')) {
			if (text[i] == '#')
				while (i < size && text[i] != '\n' && text[i] != '\r')
					i++;
			else
				i++;
		}
		start = i;
		while (i < size && text[i] > ' ' && text[i] != ',' && text[i] != ';')
			i++;
		if (i == start)
			continue;
		if (i - start == 3 && !strncasecmp(text + start, "all", 3)) {
			GuPlatform.all_targets = true;
			continue;
		}
		if (GuPlatform.target_count >= GU_MAX_TARGETS)
			return EFI_BUFFER_TOO_SMALL;
		if (!parse_bdf(text + start, i - start,
			       &GuPlatform.targets[GuPlatform.target_count]))
			return EFI_INVALID_PARAMETER;
		GuPlatform.target_count++;
	}
	return GuPlatform.all_targets || GuPlatform.target_count ? EFI_SUCCESS : EFI_NOT_FOUND;
}

EFI_STATUS gu_load_file(const char *name, const void **data, size_t *size)
{
	CHAR16 path[128];
	EFI_FILE_PROTOCOL *file = NULL;
	union { EFI_FILE_INFO info; UINT8 bytes[512]; } info;
	UINTN info_size = sizeof(info), read;
	void *buffer = NULL;
	EFI_STATUS status;

	*data = NULL;
	*size = 0;
	if (!GuPlatform.directory || !name || strncmp(name, "gpu-unlock/", 11))
		return EFI_INVALID_PARAMETER;
	const char *relative = name + 11;
	if (!*relative || strlen(relative) >= sizeof(path) / sizeof(path[0]))
		return EFI_INVALID_PARAMETER;
	for (size_t i = 0; i <= strlen(relative); i++)
		path[i] = relative[i] == '/' ? L'\\' : (CHAR16)relative[i];
	status = open_child(GuPlatform.directory, &file, path, EFI_FILE_MODE_READ, 0);
	if (EFI_ERROR(status))
		return status;
	status = file->GetInfo(file, &FileInfoGuid, &info_size, &info);
	if (!EFI_ERROR(status) &&
	    (info_size < SIZE_OF_EFI_FILE_INFO || (info.info.Attribute & EFI_FILE_DIRECTORY) ||
	     !info.info.FileSize || info.info.FileSize > 256ull * 1024 * 1024))
		status = EFI_COMPROMISED_DATA;
	if (!EFI_ERROR(status)) {
		*size = (size_t)info.info.FileSize;
		buffer = gu_alloc(*size);
		if (!buffer)
			status = EFI_OUT_OF_RESOURCES;
	}
	for (size_t done = 0; !EFI_ERROR(status) && done < *size;) {
		read = *size - done;
		status = file->Read(file, &read, (u8 *)buffer + done);
		if (!EFI_ERROR(status) && !read)
			status = EFI_END_OF_FILE;
		done += read;
	}
	file->Close(file);
	if (EFI_ERROR(status)) {
		gu_free(buffer);
		return status;
	}
	*data = buffer;
	return EFI_SUCCESS;
}

void gu_release_file(const void *data)
{
	gu_free((void *)data);
}

bool gu_device_fault(const struct pci_dev *pdev)
{
	return !pdev || pdev->fault;
}

void gu_device_fail(struct pci_dev *pdev)
{
	if (pdev)
		pdev->fault = true;
}

bool gu_device_retained(const struct pci_dev *pdev)
{
	return !pdev || pdev->retained;
}

void gu_device_retain(struct pci_dev *pdev)
{
	if (pdev)
		pdev->retained = true;
}
