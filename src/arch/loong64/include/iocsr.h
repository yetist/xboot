/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef __LOONGARCH64_IOCSR_H__
#define __LOONGARCH64_IOCSR_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <types.h>

static inline u8_t iocsr_read8(u32_t reg)
{
	u32_t v;
	__asm__ __volatile__("iocsrrd.b %0, %1" : "=r"(v) : "r"(reg) : "memory");
	return (u8_t)v;
}

static inline u16_t iocsr_read16(u32_t reg)
{
	u32_t v;
	__asm__ __volatile__("iocsrrd.h %0, %1" : "=r"(v) : "r"(reg) : "memory");
	return (u16_t)v;
}

static inline u32_t iocsr_read32(u32_t reg)
{
	u32_t v;
	__asm__ __volatile__("iocsrrd.w %0, %1" : "=r"(v) : "r"(reg) : "memory");
	return v;
}

static inline u64_t iocsr_read64(u32_t reg)
{
	u64_t v;
	__asm__ __volatile__("iocsrrd.d %0, %1" : "=r"(v) : "r"(reg) : "memory");
	return v;
}

static inline void iocsr_write8(u32_t val, u32_t reg)
{
	__asm__ __volatile__("iocsrwr.b %0, %1" : : "r"(val), "r"(reg) : "memory");
}

static inline void iocsr_write16(u32_t val, u32_t reg)
{
	__asm__ __volatile__("iocsrwr.h %0, %1" : : "r"(val), "r"(reg) : "memory");
}

static inline void iocsr_write32(u32_t val, u32_t reg)
{
	__asm__ __volatile__("iocsrwr.w %0, %1" : : "r"(val), "r"(reg) : "memory");
}

static inline void iocsr_write64(u64_t val, u32_t reg)
{
	__asm__ __volatile__("iocsrwr.d %0, %1" : : "r"(val), "r"(reg) : "memory");
}

#ifdef __cplusplus
}
#endif

#endif /* __LOONGARCH64_IOCSR_H__ */
