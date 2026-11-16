/*
 * SPDX-FileType: SOURCE
 * SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>
 * SPDX-FileContributor: Modified by Xiaotian Wu
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <xboot.h>

/* QEMU virt 通过 GED 寄存器实现关机/重启 */
#define GED_REG_BASE     0x100e001c
#define GED_RESET_REG    (GED_REG_BASE + 0x02)
#define GED_POWEROFF     0x34
#define GED_REBOOT       0x42

static int mach_detect(struct machine_t * mach)
{
  return 1;
}

static void mach_smpinit(struct machine_t * mach)
{
}

static void mach_smpboot(struct machine_t * mach, void (*func)(void))
{
  extern void sys_smp_secondary_boot(void (*func)(void));
  sys_smp_secondary_boot(func);
}

static void mach_shutdown(struct machine_t * mach)
{
  virtual_addr_t virt = phys_to_virt(IO_BASE | GED_REG_BASE);

  write8(virt, GED_POWEROFF);
}

static void mach_reboot(struct machine_t * mach)
{
  virtual_addr_t virt = phys_to_virt(IO_BASE | GED_RESET_REG);

  write8(virt, GED_REBOOT);
}

static void mach_sleep(struct machine_t * mach)
{
}

static void mach_cleanup(struct machine_t * mach)
{
}

static void mach_logger(struct machine_t * mach, const char * buf, int count)
{
  virtual_addr_t virt = 0x1fe001e0;
  int i;

  for(i = 0; i < count; i++)
  {
    while((read8(virt + 0x05) & (0x1 << 5)) == 0);
    write8(virt + 0x00, buf[i]);
  }
}

static const char * mach_uniqueid(struct machine_t * mach)
{
  return NULL;
}

static int mach_keygen(struct machine_t * mach, const char * msg, void * key)
{
  return 0;
}

static int mach_verify(struct machine_t * mach)
{
  return 1;
}

static struct machine_t mach_virt = {
  .name		= "virt",
  .desc		= "QEMU LoongArch64 Virtual Development Board",
  .detect 	= mach_detect,
  .smpinit	= mach_smpinit,
  .smpboot	= mach_smpboot,
  .shutdown	= mach_shutdown,
  .reboot		= mach_reboot,
  .sleep		= mach_sleep,
  .cleanup	= mach_cleanup,
  .logger		= mach_logger,
  .uniqueid	= mach_uniqueid,
  .keygen		= mach_keygen,
  .verify		= mach_verify,
};

static __init void mach_virt_init(void)
{
  register_machine(&mach_virt);
}

static __exit void mach_virt_exit(void)
{
  unregister_machine(&mach_virt);
}

machine_initcall(mach_virt_init);
machine_exitcall(mach_virt_exit);
