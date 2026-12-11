/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef __XBOOT_EFI_H__
#define __XBOOT_EFI_H__

/*
 * UEFI stub 与 xboot 之间传递的启动信息。
 * 结构布局必须和 src/arch/loong64/efi/stub.c 保持一致。
 */

#define XBOOT_EFI_MAGIC		0x58424f4f54454649ULL	/* "XBOOTEFI" */

struct xboot_efi_info {
	unsigned long long magic;
	unsigned long long fb_base;
	unsigned long long fb_size;
	unsigned int width;
	unsigned int height;
	unsigned int stride;
	unsigned int format;		/* EFI_GRAPHICS_PIXEL_FORMAT */
	unsigned int pixel_info[4];	/* masks for PixelBitMask */
	unsigned int reserved;
};

#endif /* __XBOOT_EFI_H__ */
