/*
 * SPDX-FileType: SOURCE
 * SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>
 * SPDX-FileContributor: Modified by Xiaotian Wu
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <xboot.h>
#include <loong64.h>
#include <iocsr.h>
#include <interrupt/interrupt.h>

/*
 * Loongson EIOINTC (LS2K2000 兼容) 扩展 I/O 中断控制器。
 *
 * 它挂在 CPUINTC 的 HWI1 (CPU 中断号 3) 上，提供 256 个中断向量。
 * 前 64 个向量在本平台上接到 LS7A PCH PIC 的 64 个输出，其余向量
 * 留给其它外设使用。
 *
 * 寄存器全部通过 IOCSR 访问，偏移与 Linux eiointc 驱动一致。
 */

#define EIOINTC_REG_NODEMAP		0x14a0
#define EIOINTC_REG_IPMAP		0x14c0
#define EIOINTC_REG_ENABLE		0x1600
#define EIOINTC_REG_BOUNCE		0x1680
#define EIOINTC_REG_ISR			0x1800
#define EIOINTC_REG_ROUTE		0x1c00

#define EIOINTC_VEC_COUNT		256
#define EIOINTC_VEC_PER_REG		64
#define EIOINTC_IRQ_BASE		32
#define EIOINTC_DEFAULT_PARENT_IRQ	3

#define PCH_PIC_LINES			64

#define LOONGARCH_IOCSR_MISC_FUNC	0x420
#define IOCSR_MISC_FUNC_EXT_IOI_EN	(1ULL << 48)

extern void pch_pic_handle_irq(int line);

struct eiointc_pdata_t {
	int parent_irq;
};

static void eiointc_enable(struct irqchip_t * chip, int offset)
{
	u32_t reg = EIOINTC_REG_ENABLE + (offset >> 5) * 4;
	u32_t val = iocsr_read32(reg);

	(void)chip;
	iocsr_write32(val | (1U << (offset & 31)), reg);
}

static void eiointc_disable(struct irqchip_t * chip, int offset)
{
	u32_t reg = EIOINTC_REG_ENABLE + (offset >> 5) * 4;
	u32_t val = iocsr_read32(reg);

	(void)chip;
	iocsr_write32(val & ~(1U << (offset & 31)), reg);
}

/*
 * 初始化路由：所有向量路由到 Node0/Core0/IP1，并全部打开。
 * 这里只使用 CPU0 处理外部中断。
 */
static void eiointc_router_init(void)
{
	u64_t misc;
	u32_t data;
	int i;

	misc = iocsr_read64(LOONGARCH_IOCSR_MISC_FUNC);
	misc |= IOCSR_MISC_FUNC_EXT_IOI_EN;
	iocsr_write64(misc, LOONGARCH_IOCSR_MISC_FUNC);

	for(i = 0; i < EIOINTC_VEC_COUNT / 32; i++)
	{
		data = (((1U << (i * 2 + 1)) << 16) | (1U << (i * 2)));
		iocsr_write32(data, EIOINTC_REG_NODEMAP + i * 4);
	}

	for(i = 0; i < EIOINTC_VEC_COUNT / 32 / 4; i++)
	{
		data = 0x02020202;	/* route to IP1 */
		iocsr_write32(data, EIOINTC_REG_IPMAP + i * 4);
	}

	for(i = 0; i < EIOINTC_VEC_COUNT / 4; i++)
	{
		data = 0x01010101;	/* route to core 0 */
		iocsr_write32(data, EIOINTC_REG_ROUTE + i * 4);
	}

	for(i = 0; i < EIOINTC_VEC_COUNT / 32; i++)
	{
		iocsr_write32(0xffffffff, EIOINTC_REG_ENABLE + i * 4);
		iocsr_write32(0xffffffff, EIOINTC_REG_BOUNCE + i * 4);
	}
}

static void eiointc_dispatch(struct irqchip_t * chip)
{
	int i;

	for(i = 0; i < EIOINTC_VEC_COUNT / EIOINTC_VEC_PER_REG; i++)
	{
		u64_t pending = iocsr_read64(EIOINTC_REG_ISR + i * 8);

		if(!pending)
			continue;

		/* write 1 to clear */
		iocsr_write64(pending, EIOINTC_REG_ISR + i * 8);

		while(pending)
		{
			int bit = __builtin_ctzll(pending);
			int irq = i * EIOINTC_VEC_PER_REG + bit;

			pending &= pending - 1;
			if(irq < PCH_PIC_LINES)
				pch_pic_handle_irq(irq);
			else if(chip->handler[irq].func)
				chip->handler[irq].func(chip->handler[irq].data);
		}
	}
}

static struct device_t * eiointc_probe(struct driver_t * drv, struct dtnode_t * n)
{
	struct eiointc_pdata_t * pdat;
	struct irqchip_t * chip;
	struct device_t * dev;
	int parent_irq;

	parent_irq = dt_read_int(n, "parent-irq", EIOINTC_DEFAULT_PARENT_IRQ);

	pdat = malloc(sizeof(struct eiointc_pdata_t));
	if(!pdat)
		return NULL;

	chip = malloc(sizeof(struct irqchip_t));
	if(!chip)
	{
		free(pdat);
		return NULL;
	}

	chip->handler = malloc(sizeof(struct irq_handler_t) * EIOINTC_VEC_COUNT);
	if(!chip->handler)
	{
		free(chip);
		free(pdat);
		return NULL;
	}

	pdat->parent_irq = parent_irq;

	chip->name = alloc_device_name(dt_read_name(n), dt_read_id(n));
	chip->base = EIOINTC_IRQ_BASE;
	chip->nirq = EIOINTC_VEC_COUNT;
	chip->enable = eiointc_enable;
	chip->disable = eiointc_disable;
	chip->settype = NULL;
	chip->dispatch = eiointc_dispatch;
	chip->priv = pdat;

	if(!(dev = register_sub_irqchip(parent_irq, chip, drv)))
	{
		free_device_name(chip->name);
		free(chip->handler);
		free(chip);
		free(pdat);
		return NULL;
	}

	eiointc_router_init();

	return dev;
}

static void eiointc_remove(struct device_t * dev)
{
	struct irqchip_t * chip = (struct irqchip_t *)dev->priv;
	struct eiointc_pdata_t * pdat = (struct eiointc_pdata_t *)chip->priv;

	if(chip)
	{
		unregister_sub_irqchip(pdat->parent_irq, chip);
		free_device_name(chip->name);
		free(chip->handler);
		free(chip);
		free(pdat);
	}
}

static void eiointc_suspend(struct device_t * dev)
{
}

static void eiointc_resume(struct device_t * dev)
{
}

static struct driver_t eiointc = {
	.name		= "irq-loongson-eiointc",
	.probe		= eiointc_probe,
	.remove		= eiointc_remove,
	.suspend	= eiointc_suspend,
	.resume		= eiointc_resume,
};

static __init void eiointc_driver_init(void)
{
	register_driver(&eiointc);
}

static __exit void eiointc_driver_exit(void)
{
	unregister_driver(&eiointc);
}

driver_initcall(eiointc_driver_init);
driver_exitcall(eiointc_driver_exit);
