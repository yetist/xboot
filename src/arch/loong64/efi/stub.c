/*
 * LoongArch UEFI loader for xboot, built as a gnu-efi application.
 *
 * gnu-efi's lib/entry.c provides _entry, calls InitializeLib() and then
 * efi_main(). This file only implements the boot logic:
 *
 *   - find a linear GOP framebuffer
 *   - load \EFI\BOOT\xboot.bin to 0x80000000
 *   - exit boot services
 *   - jump to xboot with a0 = struct xboot_efi_info
 */

#include <efi.h>
#include <efilib.h>

#include "xboot-efi.h"

#define XBOOT_LOAD_ADDR		0x80000000ULL
#define XBOOT_LOAD_PAGES	(256ULL * 1024 * 1024 / 4096)

static CHAR16 xboot_path[] = L"\\EFI\\BOOT\\xboot.bin";

static inline void uart_put(char c)
{
	volatile unsigned char * uart = (volatile unsigned char *)0x1fe001e0ULL;

	while((uart[5] & 0x20) == 0)
		;
	uart[0] = (unsigned char)c;
}

static void uart_puts(const char * s)
{
	while(*s)
		uart_put(*s++);
}

static void uart_hex(UINT64 v)
{
	int i;

	uart_put('0');
	uart_put('x');
	for(i = 15; i >= 0; i--)
	{
		int d = (v >> (i * 4)) & 0xf;

		uart_put(d < 10 ? '0' + d : 'a' + d - 10);
	}
}

static int gop_linear(EFI_GRAPHICS_OUTPUT_PROTOCOL * gop, struct xboot_efi_info * info)
{
	EFI_STATUS status;

	if(!gop || !gop->Mode || !gop->Mode->Info)
		return -1;

	if((gop->Mode->Info->PixelFormat == PixelBltOnly) ||
	   (gop->Mode->FrameBufferBase == 0) ||
	   (gop->Mode->FrameBufferSize == 0))
	{
		status = uefi_call_wrapper(gop->SetMode, 2, gop, 0);
		if(EFI_ERROR(status))
			return -1;
	}

	if((gop->Mode->Info->PixelFormat == PixelBltOnly) ||
	   (gop->Mode->FrameBufferBase == 0) ||
	   (gop->Mode->FrameBufferSize == 0))
		return -1;

	info->fb_base = gop->Mode->FrameBufferBase;
	info->fb_size = gop->Mode->FrameBufferSize;
	info->width = gop->Mode->Info->HorizontalResolution;
	info->height = gop->Mode->Info->VerticalResolution;
	info->stride = gop->Mode->Info->PixelsPerScanLine;
	info->format = gop->Mode->Info->PixelFormat;
	info->pixel_info[0] = gop->Mode->Info->PixelInformation.RedMask;
	info->pixel_info[1] = gop->Mode->Info->PixelInformation.GreenMask;
	info->pixel_info[2] = gop->Mode->Info->PixelInformation.BlueMask;
	info->pixel_info[3] = gop->Mode->Info->PixelInformation.ReservedMask;
	return 0;
}

static EFI_STATUS load_xboot(EFI_HANDLE image, UINTN * loaded_size)
{
	EFI_LOADED_IMAGE * li;
	EFI_FILE_HANDLE root, file;
	EFI_STATUS status;
	EFI_PHYSICAL_ADDRESS addr = XBOOT_LOAD_ADDR;
	UINTN total = 0;
	UINT8 * dst;

	status = uefi_call_wrapper(BS->HandleProtocol, 3, image,
			&LoadedImageProtocol, (VOID **)&li);
	if(EFI_ERROR(status) || !li)
		return status;

	root = LibOpenRoot(li->DeviceHandle);
	if(!root)
		return EFI_DEVICE_ERROR;

	status = uefi_call_wrapper(root->Open, 5, root, &file, xboot_path,
			EFI_FILE_MODE_READ, 0);
	if(EFI_ERROR(status) || !file)
	{
		uefi_call_wrapper(root->Close, 1, root);
		return status;
	}

	status = uefi_call_wrapper(BS->AllocatePages, 4, AllocateAddress,
			EfiLoaderData, XBOOT_LOAD_PAGES, &addr);
	if(EFI_ERROR(status) || (addr != XBOOT_LOAD_ADDR))
	{
		uefi_call_wrapper(file->Close, 1, file);
		uefi_call_wrapper(root->Close, 1, root);
		return EFI_OUT_OF_RESOURCES;
	}

	dst = (UINT8 *)(UINTN)addr;
	for(;;)
	{
		UINTN chunk = 1024 * 1024;

		status = uefi_call_wrapper(file->Read, 3, file, &chunk, dst + total);
		if(EFI_ERROR(status) || (chunk == 0))
			break;
		total += chunk;
		if(total >= (XBOOT_LOAD_PAGES * 4096))
			break;
	}

	uefi_call_wrapper(file->Close, 1, file);
	uefi_call_wrapper(root->Close, 1, root);

	*loaded_size = total;
	return (total > 0) ? EFI_SUCCESS : EFI_LOAD_ERROR;
}

EFI_STATUS efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE * systab)
{
	EFI_GUID gop_guid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
	EFI_GRAPHICS_OUTPUT_PROTOCOL * gop = NULL;
	struct xboot_efi_info info;
	EFI_STATUS status;
	EFI_PHYSICAL_ADDRESS map_addr = 0;
	UINTN map_size, map_key, desc_size;
	UINT32 desc_ver;
	UINTN loaded = 0;
	EFI_MEMORY_DESCRIPTOR * map;
	int i;
	void (*entry)(void *) = (void (*)(void *))(UINTN)XBOOT_LOAD_ADDR;

	(void)systab;
	uart_puts("XBOOT EFI STUB\r\n");

	status = LibLocateProtocol(&gop_guid, (VOID **)&gop);
	if(EFI_ERROR(status) || !gop)
	{
		uart_puts("no gop\r\n");
		return status;
	}

	ZeroMem(&info, sizeof(info));
	info.magic = XBOOT_EFI_MAGIC;
	if(gop_linear(gop, &info) < 0)
	{
		uart_puts("no linear gop\r\n");
		return EFI_UNSUPPORTED;
	}
	uart_puts("gop fb=");
	uart_hex(info.fb_base);
	uart_puts(" w=");
	uart_hex(info.width);
	uart_puts(" h=");
	uart_hex(info.height);
	uart_puts(" fmt=");
	uart_hex(info.format);
	uart_puts("\r\n");

	status = load_xboot(image, &loaded);
	if(EFI_ERROR(status))
	{
		uart_puts("load xboot failed\r\n");
		return status;
	}
	uart_puts("loaded xboot size=");
	uart_hex(loaded);
	uart_puts("\r\n");

	status = uefi_call_wrapper(BS->AllocatePages, 4, AllocateAnyPages,
			EfiLoaderData, 8, &map_addr);
	if(EFI_ERROR(status))
	{
		uart_puts("alloc map failed\r\n");
		return status;
	}
	map = (EFI_MEMORY_DESCRIPTOR *)(UINTN)map_addr;

	for(i = 0; i < 4; i++)
	{
		map_size = 8 * 4096;
		status = uefi_call_wrapper(BS->GetMemoryMap, 5, &map_size, map,
				&map_key, &desc_size, &desc_ver);
		if(EFI_ERROR(status))
			break;
		status = uefi_call_wrapper(BS->ExitBootServices, 2, image, map_key);
		if(!EFI_ERROR(status))
			break;
	}
	if(EFI_ERROR(status))
	{
		uart_puts("exit boot services failed\r\n");
		return status;
	}

	uart_puts("jump xboot\r\n");
	__asm__ __volatile__("dbar 0\n\tibar 0\n" : : : "memory");
	entry(&info);

	for(;;)
		;
}
