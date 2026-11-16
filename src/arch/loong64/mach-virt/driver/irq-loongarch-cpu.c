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
 * LoongArch 核内中断控制器 (CPUINTC)。
 *
 * CSR_ESTAT.IS[13:0] 保存核内中断源的状态，CSR_ECFG 中对应的位用于
 * 使能/屏蔽这些中断。核内中断号与 ESTAT.IS 的位号一一对应：
 *
 *   0 - 1   : 软件中断 SWI0/SWI1
 *   2 - 9   : 硬件中断 HWI0-HWI7 (外部中断控制器的级联输入)
 *   10      : 性能计数器中断
 *   11      : 定时器中断 TI
 *   12      : 核间中断 IPI
 *   13      : 非屏蔽中断 NMI
 *
 * 该控制器只负责分发，具体的设备处理函数通过 request_irq() 注册。
 */

static void cpuic_enable(struct irqchip_t * chip, int offset)
{
	unsigned long mask = 1UL << offset;
	unsigned long val = mask;

	__asm__ __volatile__(
		"csrxchg %0, %1, 0x4\n"
		: "+r"(val)
		: "r"(mask)
		: "memory");
}

static void cpuic_disable(struct irqchip_t * chip, int offset)
{
	unsigned long mask = 1UL << offset;
	unsigned long val = 0;

	__asm__ __volatile__(
		"csrxchg %0, %1, 0x4\n"
		: "+r"(val)
		: "r"(mask)
		: "memory");
}

static void cpuic_dispatch(struct irqchip_t * chip)
{
	unsigned int pending = (unsigned int)(csr_read(LOONGARCH_CSR_ESTAT) &
			csr_read(LOONGARCH_CSR_ECFG) & CSR_ESTAT_IS_MASK);
	int i;

	for(i = 0; i < chip->nirq; i++)
	{
		if(pending & (1U << i))
		{
			/*
			 * 定时器中断是电平式的，必须在调用处理函数前清除，
			 * 否则没有注册处理函数时会反复进入异常。
			 */
			if(i == INT_TI)
				csr_write(LOONGARCH_CSR_TICLR, 1UL);
			chip->handler[i].func(chip->handler[i].data);
		}
	}
}

static struct device_t * cpuic_probe(struct driver_t * drv, struct dtnode_t * n)
{
	struct irqchip_t * chip;
	struct device_t * dev;

	chip = malloc(sizeof(struct irqchip_t));
	if(!chip)
		return NULL;

	chip->handler = malloc(sizeof(struct irq_handler_t) * EXCCODE_INT_NUM);
	if(!chip->handler)
	{
		free(chip);
		return NULL;
	}

	chip->name = alloc_device_name(dt_read_name(n), dt_read_id(n));
	chip->base = 0;
	chip->nirq = EXCCODE_INT_NUM;
	chip->enable = cpuic_enable;
	chip->disable = cpuic_disable;
	chip->settype = NULL;
	chip->dispatch = cpuic_dispatch;
	chip->priv = NULL;

	if(!(dev = register_irqchip(chip, drv)))
	{
		free_device_name(chip->name);
		free(chip->handler);
		free(chip);
		return NULL;
	}
	return dev;
}

static void cpuic_remove(struct device_t * dev)
{
	struct irqchip_t * chip = (struct irqchip_t *)dev->priv;

	if(chip)
	{
		unregister_irqchip(chip);
		free_device_name(chip->name);
		free(chip->handler);
		free(chip);
	}
}

static void cpuic_suspend(struct device_t * dev)
{
}

static void cpuic_resume(struct device_t * dev)
{
}

static struct driver_t cpuic = {
	.name		= "irq-loongarch-cpu",
	.probe		= cpuic_probe,
	.remove		= cpuic_remove,
	.suspend	= cpuic_suspend,
	.resume		= cpuic_resume,
};

static __init void cpuic_driver_init(void)
{
	register_driver(&cpuic);
}

static __exit void cpuic_driver_exit(void)
{
	unregister_driver(&cpuic);
}

driver_initcall(cpuic_driver_init);
driver_exitcall(cpuic_driver_exit);
