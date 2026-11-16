/*
 * SPDX-FileType: SOURCE
 * SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>
 * SPDX-FileContributor: Modified by Xiaotian Wu
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <xboot.h>

/*
 * QEMU LoongArch virt 使用 Loongson IPI 控制器唤醒从核：
 *   - 主核先把从核入口地址写入目标核的 MBUF0 (IOCSR 0x1020)；
 *   - 再向目标核发送 IPI0；
 *   - 从核的 boot rom 在 MBUF0 非零后读取入口地址并跳转。
 *
 * 这里只负责把从核拉到 _secondary_start，真正要执行的函数通过
 * __smp_entry 传递，从核建立好栈和分页后再调用它。
 */

#define IOCSR_IPI_SEND			0x1040
#define IOCSR_MBUF_SEND			0x1048

#define IOCSR_IPI_SEND_BLOCKING		(1U << 31)
#define IOCSR_MBUF_SEND_BLOCKING	(1ULL << 31)
#define IOCSR_MBUF_SEND_BUF_SHIFT	32
#define IOCSR_MBUF_SEND_CPU_SHIFT	16
#define IOCSR_MBUF_SEND_BOX_SHIFT	2
#define IOCSR_MBUF_SEND_BOX_LO(box)	((box) << 1)
#define IOCSR_MBUF_SEND_BOX_HI(box)	(((box) << 1) + 1)
#define IOCSR_MBUF_SEND_H32_MASK	0xffffffff00000000ULL

extern void _secondary_start(void);

static void (* volatile __smp_entry)(void) = NULL;
static volatile int __smp_ready = 0;
static volatile unsigned long __smp_online = 1UL;	/* CPU0 一定在线 */

static void iocsr_write32(u32_t val, u32_t reg)
{
	__asm__ __volatile__("iocsrwr.w %0, %1" : : "r"(val), "r"(reg) : "memory");
}

static void iocsr_write64(u64_t val, u32_t reg)
{
	__asm__ __volatile__("iocsrwr.d %0, %1" : : "r"(val), "r"(reg) : "memory");
}

static void smp_mail_send(u64_t data, int cpu, int mailbox)
{
	u64_t val;

	/* 高 32 位 */
	val = IOCSR_MBUF_SEND_BLOCKING;
	val |= (u64_t)(IOCSR_MBUF_SEND_BOX_HI(mailbox) << IOCSR_MBUF_SEND_BOX_SHIFT);
	val |= (u64_t)cpu << IOCSR_MBUF_SEND_CPU_SHIFT;
	val |= (data & IOCSR_MBUF_SEND_H32_MASK);
	iocsr_write64(val, IOCSR_MBUF_SEND);

	/* 低 32 位 */
	val = IOCSR_MBUF_SEND_BLOCKING;
	val |= (u64_t)(IOCSR_MBUF_SEND_BOX_LO(mailbox) << IOCSR_MBUF_SEND_BOX_SHIFT);
	val |= (u64_t)cpu << IOCSR_MBUF_SEND_CPU_SHIFT;
	val |= (data << IOCSR_MBUF_SEND_BUF_SHIFT) & IOCSR_MBUF_SEND_H32_MASK;
	iocsr_write64(val, IOCSR_MBUF_SEND);
}

static void smp_ipi_send(int cpu)
{
	u32_t val = IOCSR_IPI_SEND_BLOCKING | ((u32_t)cpu << IOCSR_MBUF_SEND_CPU_SHIFT);

	iocsr_write32(val, IOCSR_IPI_SEND);
}

/*
 * 从核上运行的入口，负责等待主核设置好 __smp_entry。
 */
void sys_smp_secondary_startup(int cpu)
{
	if(cpu <= 0 || cpu >= CONFIG_MAX_SMP_CPUS)
	{
		while(1)
			__asm__ __volatile__("idle 0" : : : "memory");
	}

	/* 告诉主核本核已经启动 */
	__sync_fetch_and_or(&__smp_online, 1UL << cpu);

	/*
	 * 打开本核的定时器中断。全局中断在 CPU0 上由 late_initcall
	 * 打开，从核则在这里打开，这样在从核上启动的定时器也能工作。
	 */
	{
		unsigned long mask = 1UL << INT_TI;
		unsigned long val = mask;
		__asm__ __volatile__("csrxchg %0, %1, 0x4" : "+r"(val) : "r"(mask) : "memory");
	}
	local_irq_enable();

	/* 等待主核设置 __smp_entry */
	while(!__smp_ready)
		__asm__ __volatile__("nop" : : : "memory");
	smp_mb();

	if(__smp_entry)
		__smp_entry();

	while(1)
		__asm__ __volatile__("idle 0" : : : "memory");
}

void sys_smp_secondary_boot(void (*func)(void))
{
	u64_t entry = (u64_t)(unsigned long)_secondary_start;
	int i;

	__smp_entry = func;
	smp_mb();
	__smp_ready = 1;
	smp_mb();

	for(i = 1; i < CONFIG_MAX_SMP_CPUS; i++)
	{
		smp_mail_send(entry, i, 0);
		smp_ipi_send(i);
	}

	/*
	 * 等待从核报到。实际 CPU 数可能小于 CONFIG_MAX_SMP_CPUS
	 * (例如 qemu -smp 1)，未启动的 CPU 从调度器中摘除，避免任务
	 * 被分配到永远不会运行的调度队列。
	 */
	for(i = 0; i < 20; i++)
	{
		unsigned long expect = (CONFIG_MAX_SMP_CPUS >= 64) ? ~0UL :
				((1UL << CONFIG_MAX_SMP_CPUS) - 1);
		if(__atomic_load_n(&__smp_online, __ATOMIC_ACQUIRE) == expect)
			break;
		mdelay(1);
	}

	for(i = 1; i < CONFIG_MAX_SMP_CPUS; i++)
	{
		if(!(__atomic_load_n(&__smp_online, __ATOMIC_ACQUIRE) & (1UL << i)))
		{
			spin_lock(&__sched[i].lock);
			__sched[i].weight = ~0ULL;
			spin_unlock(&__sched[i].lock);
		}
	}
}
