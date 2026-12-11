/*
 * SPDX-FileType: SOURCE
 * SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>
 * SPDX-FileContributor: Modified by Xiaotian Wu
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <xboot.h>
#include <loong64.h>
#include <xboot-efi.h>
#include <framebuffer/framebuffer.h>

/*
 * 使用 UEFI stub 通过 a0 传入的 GOP framebuffer。
 * stub 必须在 ExitBootServices 之前把 GOP 的线性 framebuffer 信息
 * 填进 struct xboot_efi_info，之后 xboot 直接写这块内存。
 */

struct fb_efi_pdata_t {
	void * fb;
	int width;
	int height;
	int stride;
	int format;
	u32_t pixel_info[4];
	int brightness;
};

extern void * __efi_boot_info;

static void fb_efi_setbl(struct framebuffer_t * fb, int brightness)
{
	struct fb_efi_pdata_t * pdat = (struct fb_efi_pdata_t *)fb->priv;

	pdat->brightness = brightness;
}

static int fb_efi_getbl(struct framebuffer_t * fb)
{
	struct fb_efi_pdata_t * pdat = (struct fb_efi_pdata_t *)fb->priv;

	return pdat->brightness;
}

static struct surface_t * fb_efi_create(struct framebuffer_t * fb)
{
	struct fb_efi_pdata_t * pdat = (struct fb_efi_pdata_t *)fb->priv;

	return surface_alloc(pdat->width, pdat->height);
}

static void fb_efi_destroy(struct framebuffer_t * fb, struct surface_t * s)
{
	surface_free(s);
}

static u32_t fb_efi_scale(u32_t v, u32_t mask)
{
	int shift, bits;
	u32_t max;

	if(!mask)
		return 0;

	shift = __builtin_ctz(mask);
	bits = __builtin_popcount(mask);
	if(bits >= 8)
		return (v >> (bits - 8)) << shift;

	max = (1U << bits) - 1;
	return (((v * max) + 127) / 255) << shift;
}

static void fb_efi_present(struct framebuffer_t * fb, struct surface_t * s, struct region_list_t * rl)
{
	struct fb_efi_pdata_t * pdat = (struct fb_efi_pdata_t *)fb->priv;
	u8_t * src = (u8_t *)s->pixels;
	u8_t * dst = (u8_t *)pdat->fb;
	int y, x;

	if(pdat->format == 1)
	{
		/* EFI BGRX: xboot 的 ARGB surface 字节序也是 B,G,R,A */
		for(y = 0; y < pdat->height; y++)
			memcpy(dst + y * pdat->stride * 4,
				src + y * s->stride, pdat->width * 4);
	}
	else if(pdat->format == 0)
	{
		/* EFI RGBX: 交换 R/B */
		for(y = 0; y < pdat->height; y++)
		{
			u32_t * sp = (u32_t *)(src + y * s->stride);
			u32_t * dp = (u32_t *)(dst + y * pdat->stride * 4);

			for(x = 0; x < pdat->width; x++)
			{
				u32_t v = sp[x];
				dp[x] = (v & 0xff00ff00) | ((v & 0x00ff0000) >> 16) | ((v & 0x000000ff) << 16);
			}
		}
	}
	else if(pdat->format == 2)
	{
		u32_t rmask = pdat->pixel_info[0];
		u32_t gmask = pdat->pixel_info[1];
		u32_t bmask = pdat->pixel_info[2];

		for(y = 0; y < pdat->height; y++)
		{
			u32_t * sp = (u32_t *)(src + y * s->stride);
			u32_t * dp = (u32_t *)(dst + y * pdat->stride * 4);

			for(x = 0; x < pdat->width; x++)
			{
				u32_t v = sp[x];
				dp[x] = fb_efi_scale((v >> 16) & 0xff, rmask) |
					fb_efi_scale((v >> 8) & 0xff, gmask) |
					fb_efi_scale(v & 0xff, bmask);
			}
		}
	}
}

static struct device_t * fb_efi_probe(struct driver_t * drv, struct dtnode_t * n)
{
	struct fb_efi_pdata_t * pdat;
	struct framebuffer_t * fb;
	struct device_t * dev;
	struct xboot_efi_info * info = (struct xboot_efi_info *)__efi_boot_info;

	if(!info || (info->magic != XBOOT_EFI_MAGIC))
		return NULL;
	if(!info->fb_base || !info->width || !info->height || !info->stride)
		return NULL;
	if(info->format > 2)
		return NULL;

	pdat = malloc(sizeof(struct fb_efi_pdata_t));
	if(!pdat)
		return NULL;

	pdat->fb = (void *)(virtual_addr_t)(IO_BASE | info->fb_base);
	pdat->width = info->width;
	pdat->height = info->height;
	pdat->stride = info->stride;
	pdat->format = info->format;
	pdat->pixel_info[0] = info->pixel_info[0];
	pdat->pixel_info[1] = info->pixel_info[1];
	pdat->pixel_info[2] = info->pixel_info[2];
	pdat->pixel_info[3] = info->pixel_info[3];
	pdat->brightness = 1000;

	fb = malloc(sizeof(struct framebuffer_t));
	if(!fb)
	{
		free(pdat);
		return NULL;
	}

	fb->name = alloc_device_name(dt_read_name(n), dt_read_id(n));
	fb->width = pdat->width;
	fb->height = pdat->height;
	fb->pwidth = dt_read_int(n, "physical-width", pdat->width * 254 / 960);
	fb->pheight = dt_read_int(n, "physical-height", pdat->height * 254 / 960);
	fb->setbl = fb_efi_setbl;
	fb->getbl = fb_efi_getbl;
	fb->create = fb_efi_create;
	fb->destroy = fb_efi_destroy;
	fb->present = fb_efi_present;
	fb->priv = pdat;

	if(!(dev = register_framebuffer(fb, drv)))
	{
		free_device_name(fb->name);
		free(fb->priv);
		free(fb);
		return NULL;
	}
	return dev;
}

static void fb_efi_remove(struct device_t * dev)
{
	struct framebuffer_t * fb = (struct framebuffer_t *)dev->priv;

	if(fb)
	{
		unregister_framebuffer(fb);
		free_device_name(fb->name);
		free(fb->priv);
		free(fb);
	}
}

static void fb_efi_suspend(struct device_t * dev)
{
}

static void fb_efi_resume(struct device_t * dev)
{
}

static struct driver_t fb_efi = {
	.name		= "fb-efi",
	.probe		= fb_efi_probe,
	.remove		= fb_efi_remove,
	.suspend	= fb_efi_suspend,
	.resume		= fb_efi_resume,
};

static __init void fb_efi_driver_init(void)
{
	register_driver(&fb_efi);
}

static __exit void fb_efi_driver_exit(void)
{
	unregister_driver(&fb_efi);
}

driver_initcall(fb_efi_driver_init);
driver_exitcall(fb_efi_driver_exit);
