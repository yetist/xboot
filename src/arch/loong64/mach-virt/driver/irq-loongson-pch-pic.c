/*
 * SPDX-FileType: SOURCE
 * SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>
 * SPDX-FileContributor: Modified by Xiaotian Wu
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <xboot.h>
#include <loong64.h>
#include <interrupt/interrupt.h>

/*
 * LS7A PCH PIC，64 个中断输入，输出接到 EIOINTC 的 0~63 号向量。
 * UART0~3 分别是 PCH 的 2~5 号输入，RTC 是 6 号输入。
 */

#define PCH_PIC_MASK			0x20
#define PCH_PIC_HTMSI_EN		0x40
#define PCH_PIC_EDGE			0x60
#define PCH_PIC_CLR			0x80
#define PCH_PIC_AUTO0			0xc0
#define PCH_PIC_AUTO1			0xe0
#define PCH_PIC_ROUTE(irq)		(0x100 + (irq))
#define PCH_PIC_HTVEC(irq)		(0x200 + (irq))
#define PCH_PIC_INT_STATUS		0x3a0
#define PCH_PIC_POL			0x3e0

#define PCH_PIC_IRQ_BASE		288
#define PCH_PIC_NIRQ			64
#define PCH_PIC_REGS_PER_WORD		32

struct pch_pic_pdata_t {
	virtual_addr_t virt;
};

static struct irqchip_t * pch_pic_chip = NULL;

static void pch_pic_write_mask(struct pch_pic_pdata_t * pdat, int offset, int masked)
{
	u32_t reg = PCH_PIC_MASK + (offset / PCH_PIC_REGS_PER_WORD) * 4;
	u32_t bit = 1U << (offset % PCH_PIC_REGS_PER_WORD);
	u32_t val = read32(pdat->virt + reg);

	if(masked)
		val |= bit;
	else
		val &= ~bit;
	write32(pdat->virt + reg, val);
}

static void pch_pic_enable(struct irqchip_t * chip, int offset)
{
	struct pch_pic_pdata_t * pdat = (struct pch_pic_pdata_t *)chip->priv;

	pch_pic_write_mask(pdat, offset, 0);
}

static void pch_pic_disable(struct irqchip_t * chip, int offset)
{
	struct pch_pic_pdata_t * pdat = (struct pch_pic_pdata_t *)chip->priv;

	pch_pic_write_mask(pdat, offset, 1);
}

static void pch_pic_settype(struct irqchip_t * chip, int offset, enum irq_type_t type)
{
	struct pch_pic_pdata_t * pdat = (struct pch_pic_pdata_t *)chip->priv;
	u32_t edge_reg = PCH_PIC_EDGE + (offset / PCH_PIC_REGS_PER_WORD) * 4;
	u32_t pol_reg = PCH_PIC_POL + (offset / PCH_PIC_REGS_PER_WORD) * 4;
	u32_t bit = 1U << (offset % PCH_PIC_REGS_PER_WORD);
	u32_t edge = read32(pdat->virt + edge_reg);
	u32_t pol = read32(pdat->virt + pol_reg);

	switch(type)
	{
	case IRQ_TYPE_EDGE_RISING:
		edge |= bit;
		pol &= ~bit;
		break;

	case IRQ_TYPE_EDGE_FALLING:
		edge |= bit;
		pol |= bit;
		break;

	case IRQ_TYPE_LEVEL_LOW:
		edge &= ~bit;
		pol |= bit;
		break;

	case IRQ_TYPE_LEVEL_HIGH:
	case IRQ_TYPE_NONE:
	default:
		edge &= ~bit;
		pol &= ~bit;
		break;
	}

	write32(pdat->virt + edge_reg, edge);
	write32(pdat->virt + pol_reg, pol);
}

static void pch_pic_reset(struct pch_pic_pdata_t * pdat)
{
	int i;

	for(i = 0; i < PCH_PIC_NIRQ; i++)
	{
		write8(pdat->virt + PCH_PIC_HTVEC(i), i);
		write8(pdat->virt + PCH_PIC_ROUTE(i), 1);	/* route to HT0 */
	}

	for(i = 0; i < PCH_PIC_NIRQ / PCH_PIC_REGS_PER_WORD; i++)
	{
		write32(pdat->virt + PCH_PIC_MASK + i * 4, 0xffffffff);
		write32(pdat->virt + PCH_PIC_CLR + i * 4, 0xffffffff);
		write32(pdat->virt + PCH_PIC_AUTO0 + i * 4, 0);
		write32(pdat->virt + PCH_PIC_AUTO1 + i * 4, 0);
		write32(pdat->virt + PCH_PIC_HTMSI_EN + i * 4, 0xffffffff);
	}
}

/*
 * 由 EIOINTC 分发函数调用。line 0~63 对应 PCH PIC 的输入，
 * 也就是 EIOINTC 的 0~63 号向量。
 */
void pch_pic_handle_irq(int line)
{
	struct irqchip_t * chip = pch_pic_chip;
	struct pch_pic_pdata_t * pdat;
	u32_t bit;
	u32_t status;
	u32_t edge;

	if(!chip || (line < 0) || (line >= PCH_PIC_NIRQ))
		return;

	pdat = (struct pch_pic_pdata_t *)chip->priv;
	bit = 1U << (line % PCH_PIC_REGS_PER_WORD);
	status = read32(pdat->virt + PCH_PIC_INT_STATUS +
			(line / PCH_PIC_REGS_PER_WORD) * 4);
	if(!(status & bit))
		return;

	if(chip->handler[line].func)
		chip->handler[line].func(chip->handler[line].data);

	/* 边沿触发中断需要写 1 清除 */
	edge = read32(pdat->virt + PCH_PIC_EDGE +
			(line / PCH_PIC_REGS_PER_WORD) * 4);
	if(edge & bit)
		write32(pdat->virt + PCH_PIC_CLR +
			(line / PCH_PIC_REGS_PER_WORD) * 4, bit);
}

static struct device_t * pch_pic_probe(struct driver_t * drv, struct dtnode_t * n)
{
	struct pch_pic_pdata_t * pdat;
	struct irqchip_t * chip;
	struct device_t * dev;
	virtual_addr_t virt = phys_to_virt(IO_BASE | dt_read_address(n));

	pdat = malloc(sizeof(struct pch_pic_pdata_t));
	if(!pdat)
		return NULL;

	chip = malloc(sizeof(struct irqchip_t));
	if(!chip)
	{
		free(pdat);
		return NULL;
	}

	chip->handler = malloc(sizeof(struct irq_handler_t) * PCH_PIC_NIRQ);
	if(!chip->handler)
	{
		free(chip);
		free(pdat);
		return NULL;
	}

	pdat->virt = virt;

	chip->name = alloc_device_name(dt_read_name(n), dt_read_id(n));
	chip->base = PCH_PIC_IRQ_BASE;
	chip->nirq = PCH_PIC_NIRQ;
	chip->enable = pch_pic_enable;
	chip->disable = pch_pic_disable;
	chip->settype = pch_pic_settype;
	chip->dispatch = NULL;
	chip->priv = pdat;

	if(!(dev = register_irqchip(chip, drv)))
	{
		free_device_name(chip->name);
		free(chip->handler);
		free(chip);
		free(pdat);
		return NULL;
	}

	pch_pic_reset(pdat);
	pch_pic_chip = chip;

	return dev;
}

static void pch_pic_remove(struct device_t * dev)
{
	struct irqchip_t * chip = (struct irqchip_t *)dev->priv;
	struct pch_pic_pdata_t * pdat = (struct pch_pic_pdata_t *)chip->priv;

	if(chip)
	{
		if(pch_pic_chip == chip)
			pch_pic_chip = NULL;
		unregister_irqchip(chip);
		free_device_name(chip->name);
		free(chip->handler);
		free(chip);
		free(pdat);
	}
}

static void pch_pic_suspend(struct device_t * dev)
{
}

static void pch_pic_resume(struct device_t * dev)
{
}

static struct driver_t pch_pic = {
	.name		= "irq-loongson-pch-pic",
	.probe		= pch_pic_probe,
	.remove		= pch_pic_remove,
	.suspend	= pch_pic_suspend,
	.resume		= pch_pic_resume,
};

static __init void pch_pic_driver_init(void)
{
	register_driver(&pch_pic);
}

static __exit void pch_pic_driver_exit(void)
{
	unregister_driver(&pch_pic);
}

driver_initcall(pch_pic_driver_init);
driver_exitcall(pch_pic_driver_exit);
