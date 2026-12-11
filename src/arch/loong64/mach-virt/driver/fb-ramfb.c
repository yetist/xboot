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

extern void * __efi_boot_info;

/*
 * QEMU ramfb: 通过 fw_cfg 的 "etc/ramfb" 文件把一个 guest 物理地址
 * 交给 QEMU 作为扫描输出。QEMU 需要启动时加 "-device ramfb"。
 *
 * fw_cfg MMIO:
 *   0x00 : data     (big-endian, 这里使用 1 字节访问)
 *   0x08 : selector (big-endian, 16-bit)
 *
 * ramfb 配置结构 (big-endian):
 *   u64 addr; u32 fourcc; u32 flags; u32 width; u32 height; u32 stride;
 */

#define FW_CFG_DATA			0x00
#define FW_CFG_SELECTOR			0x08
#define FW_CFG_DMA			0x10
#define FW_CFG_FILE_DIR			0x19
#define FW_CFG_MAX_DIR_ENTRIES		1024

#define FW_CFG_DMA_CTL_ERROR		0x01
#define FW_CFG_DMA_CTL_SELECT		0x08
#define FW_CFG_DMA_CTL_WRITE		0x10

#define DRM_FORMAT_XRGB8888		0x34325258	/* 'XR24' */

struct fw_cfg_t {
	virtual_addr_t base;
};

struct fw_cfg_dma_t {
	volatile u32_t control;
	u32_t length;
	u64_t address;
} __attribute__((packed, aligned(8)));

struct fb_ramfb_pdata_t {
	virtual_addr_t cfg;
	void * vram;
	int width;
	int height;
	int brightness;
};

static void fw_cfg_select(struct fw_cfg_t * f, u16_t selector)
{
	/* selector 是 big-endian，QEMU 会按设备字节序转换 */
	write16(f->base + FW_CFG_SELECTOR, __builtin_bswap16(selector));
}

static u8_t fw_cfg_read8(struct fw_cfg_t * f)
{
	return read8(f->base + FW_CFG_DATA);
}

static u16_t fw_cfg_read_be16(struct fw_cfg_t * f)
{
	u16_t val = 0;
	int i;

	for(i = 0; i < 2; i++)
		val = (val << 8) | fw_cfg_read8(f);
	return val;
}

static u32_t fw_cfg_read_be32(struct fw_cfg_t * f)
{
	u32_t val = 0;
	int i;

	for(i = 0; i < 4; i++)
		val = (val << 8) | fw_cfg_read8(f);
	return val;
}

static void put_be32(u8_t * p, u32_t val)
{
	int i;

	for(i = 3; i >= 0; i--)
		*p++ = (val >> (i * 8)) & 0xff;
}

static void put_be64(u8_t * p, u64_t val)
{
	int i;

	for(i = 7; i >= 0; i--)
		*p++ = (val >> (i * 8)) & 0xff;
}

/*
 * QEMU 从 v2.4 起不再支持通过 data 端口写入 fw_cfg，写文件必须走
 * DMA 接口。这里只需要把 28 字节的 ramfb 配置写进 "etc/ramfb"。
 */
static int fw_cfg_dma_write(struct fw_cfg_t * f, u16_t selector,
		void * buf, u32_t len)
{
	struct fw_cfg_dma_t dma;
	u64_t dma_phys;
	u32_t ctl;
	int i;

	dma.control = __builtin_bswap32(FW_CFG_DMA_CTL_SELECT |
			FW_CFG_DMA_CTL_WRITE | ((u32_t)selector << 16));
	dma.length = __builtin_bswap32(len);
	dma.address = __builtin_bswap64(virt_to_phys((virtual_addr_t)buf));
	smp_mb();

	dma_phys = virt_to_phys((virtual_addr_t)&dma);
	write64(f->base + FW_CFG_DMA, __builtin_bswap64(dma_phys));

	for(i = 0; i < 100000; i++)
	{
		ctl = __builtin_bswap32(dma.control);
		if(ctl == 0)
			return 0;
		if(ctl & FW_CFG_DMA_CTL_ERROR)
			return -1;
		smp_mb();
	}
	return -1;
}

static int fw_cfg_find_file(struct fw_cfg_t * f, const char * name,
		u16_t * selector, u32_t * size)
{
	u32_t count;
	u32_t i, j;
	char entry[56];

	fw_cfg_select(f, FW_CFG_FILE_DIR);
	count = fw_cfg_read_be32(f);
	if((count == 0) || (count > FW_CFG_MAX_DIR_ENTRIES))
		return -1;

	for(i = 0; i < count; i++)
	{
		u32_t sz = fw_cfg_read_be32(f);
		u16_t sel = fw_cfg_read_be16(f);

		(void)fw_cfg_read_be16(f);	/* reserved */
		for(j = 0; j < sizeof(entry); j++)
			entry[j] = fw_cfg_read8(f);
		entry[sizeof(entry) - 1] = '\0';

		if(!strcmp(entry, name))
		{
			*selector = sel;
			*size = sz;
			return 0;
		}
	}
	return -1;
}

static void fb_ramfb_setbl(struct framebuffer_t * fb, int brightness)
{
	struct fb_ramfb_pdata_t * pdat = (struct fb_ramfb_pdata_t *)fb->priv;

	pdat->brightness = brightness;
}

static int fb_ramfb_getbl(struct framebuffer_t * fb)
{
	struct fb_ramfb_pdata_t * pdat = (struct fb_ramfb_pdata_t *)fb->priv;

	return pdat->brightness;
}

static struct surface_t * fb_ramfb_create(struct framebuffer_t * fb)
{
	struct fb_ramfb_pdata_t * pdat = (struct fb_ramfb_pdata_t *)fb->priv;

	return surface_alloc(pdat->width, pdat->height);
}

static void fb_ramfb_destroy(struct framebuffer_t * fb, struct surface_t * s)
{
	surface_free(s);
}

static void fb_ramfb_present(struct framebuffer_t * fb, struct surface_t * s, struct region_list_t * rl)
{
	struct fb_ramfb_pdata_t * pdat = (struct fb_ramfb_pdata_t *)fb->priv;

	memcpy(pdat->vram, s->pixels, s->pixlen);
}

static int fb_ramfb_config(struct fb_ramfb_pdata_t * pdat, u16_t selector)
{
	struct fw_cfg_t f;
	u8_t cfg[28];
	u64_t addr;

	f.base = pdat->cfg;
	addr = virt_to_phys((virtual_addr_t)pdat->vram);

	put_be64(&cfg[0], addr);
	put_be32(&cfg[8], DRM_FORMAT_XRGB8888);
	put_be32(&cfg[12], 0);
	put_be32(&cfg[16], pdat->width);
	put_be32(&cfg[20], pdat->height);
	put_be32(&cfg[24], pdat->width * 4);

	return fw_cfg_dma_write(&f, selector, cfg, sizeof(cfg));
}

static struct device_t * fb_ramfb_probe(struct driver_t * drv, struct dtnode_t * n)
{
	struct fb_ramfb_pdata_t * pdat;
	struct framebuffer_t * fb;
	struct device_t * dev;
	struct fw_cfg_t f;
	struct xboot_efi_info * info = (struct xboot_efi_info *)__efi_boot_info;
	u16_t selector;
	u32_t size;

	/* UEFI 启动时由 fb-efi 接管固件 framebuffer */
	if(info && (info->magic == XBOOT_EFI_MAGIC))
		return NULL;

	pdat = malloc(sizeof(struct fb_ramfb_pdata_t));
	if(!pdat)
		return NULL;

	pdat->cfg = phys_to_virt(IO_BASE | dt_read_address(n));
	pdat->width = dt_read_int(n, "width", 1024);
	pdat->height = dt_read_int(n, "height", 768);
	pdat->brightness = 1000;

	f.base = pdat->cfg;
	if(fw_cfg_find_file(&f, "etc/ramfb", &selector, &size) < 0)
	{
		free(pdat);
		return NULL;
	}

	pdat->vram = malloc(pdat->width * pdat->height * 4);
	if(!pdat->vram)
	{
		free(pdat);
		return NULL;
	}
	memset(pdat->vram, 0, pdat->width * pdat->height * 4);
	if(fb_ramfb_config(pdat, selector) < 0)
	{
		free(pdat->vram);
		free(pdat);
		return NULL;
	}

	fb = malloc(sizeof(struct framebuffer_t));
	if(!fb)
	{
		free(pdat->vram);
		free(pdat);
		return NULL;
	}

	fb->name = alloc_device_name(dt_read_name(n), dt_read_id(n));
	fb->width = pdat->width;
	fb->height = pdat->height;
	fb->pwidth = dt_read_int(n, "physical-width", 271);
	fb->pheight = dt_read_int(n, "physical-height", 203);
	fb->setbl = fb_ramfb_setbl;
	fb->getbl = fb_ramfb_getbl;
	fb->create = fb_ramfb_create;
	fb->destroy = fb_ramfb_destroy;
	fb->present = fb_ramfb_present;
	fb->priv = pdat;

	if(!(dev = register_framebuffer(fb, drv)))
	{
		free_device_name(fb->name);
		free(pdat->vram);
		free(fb->priv);
		free(fb);
		return NULL;
	}
	return dev;
}

static void fb_ramfb_remove(struct device_t * dev)
{
	struct framebuffer_t * fb = (struct framebuffer_t *)dev->priv;

	if(fb)
	{
		struct fb_ramfb_pdata_t * pdat = (struct fb_ramfb_pdata_t *)fb->priv;

		unregister_framebuffer(fb);
		free_device_name(fb->name);
		free(pdat->vram);
		free(fb->priv);
		free(fb);
	}
}

static void fb_ramfb_suspend(struct device_t * dev)
{
}

static void fb_ramfb_resume(struct device_t * dev)
{
}

static struct driver_t fb_ramfb = {
	.name		= "fb-ramfb",
	.probe		= fb_ramfb_probe,
	.remove		= fb_ramfb_remove,
	.suspend	= fb_ramfb_suspend,
	.resume		= fb_ramfb_resume,
};

static __init void fb_ramfb_driver_init(void)
{
	register_driver(&fb_ramfb);
}

static __exit void fb_ramfb_driver_exit(void)
{
	unregister_driver(&fb_ramfb);
}

driver_initcall(fb_ramfb_driver_init);
driver_exitcall(fb_ramfb_driver_exit);
