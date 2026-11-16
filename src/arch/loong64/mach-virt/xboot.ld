OUTPUT_FORMAT("elf64-loongarch", "elf64-loongarch", "elf64-loongarch")
OUTPUT_ARCH(loongarch)
ENTRY(_start)

STACK_SIZE = 0x100000 * 4;

/*
 * QEMU LoongArch virt 的内存布局：
 *   0x00000000 - 0x0fffffff  低 256MB (loongarch.lowram)
 *   0x80000000 - 0x8fffffff  高 256MB (loongarch.highram, -m 512M)
 * 高地址窗口是 RAM 的别名，镜像由 QEMU 按 ELF 的物理地址装载到
 * 0x80000000。这里把 dma/heap 都放在 1GB 以内，保证 -m 512M 也能启动。
 */
MEMORY
{
	ram  : org = 0x80000000, len = 32M
	dma  : org = 0x82000000, len = 16M
	heap : org = 0x83000000, len = 208M
}

SECTIONS
{
    /* . = 0x9000000000200000; */
    .text :
    {
		PROVIDE(__image_start = .);
		PROVIDE(__text_start = .);
        .obj/arch/loong64/mach-virt/start.o (.text*)
        .obj/arch/loong64/mach-virt/sys-smp.o (.text*)
        *(.text*)
        *(.init.text)
        *(.exit.text)
        *(.iplt)
        *(.note.gnu.build-id)
        PROVIDE(__text_end = .);
    } > ram

    .initcall ALIGN(8) :
    {
        PROVIDE(__initcall_start = .);
        KEEP(*(.initcall_0.text))
        KEEP(*(.initcall_1.text))
        KEEP(*(.initcall_2.text))
        KEEP(*(.initcall_3.text))
        KEEP(*(.initcall_4.text))
        KEEP(*(.initcall_5.text))
        KEEP(*(.initcall_6.text))
        KEEP(*(.initcall_7.text))
        KEEP(*(.initcall_8.text))
        KEEP(*(.initcall_9.text))
        PROVIDE(__initcall_end = .);
    } > ram

    .exitcall ALIGN(8) :
    {
      PROVIDE(__exitcall_start = .);
      KEEP(*(.exitcall_9.text))
      KEEP(*(.exitcall_8.text))
      KEEP(*(.exitcall_7.text))
      KEEP(*(.exitcall_6.text))
      KEEP(*(.exitcall_5.text))
      KEEP(*(.exitcall_4.text))
      KEEP(*(.exitcall_3.text))
      KEEP(*(.exitcall_2.text))
      KEEP(*(.exitcall_1.text))
      KEEP(*(.exitcall_0.text))
      PROVIDE(__exitcall_end = .);
    } > ram

    .ksymtab ALIGN(16) :
    {
      PROVIDE(__ksymtab_start = .);
      KEEP(*(.ksymtab.text))
      PROVIDE(__ksymtab_end = .);
    } > ram

    .romdisk ALIGN(8) :
    {
      PROVIDE(__romdisk_start = .);
      KEEP(*(.romdisk))
      PROVIDE(__romdisk_end = .);
    } > ram

    .rodata ALIGN(8):
    {
      PROVIDE(__rodata_start = .);
      *(.rodata*)
      *(.srodata*)
      PROVIDE(__rodata_end = .);
    } > ram

    .data ALIGN(8) :
    {
      PROVIDE(__data_start = .);
      *(.sdata*)
      *(.data*)
      . = ALIGN(8);
      PROVIDE(__data_end = .);
      PROVIDE(__image_end = .);
    } > ram

    .bss ALIGN(8) (NOLOAD) :
    {
      PROVIDE(__bss_start = .);
      *(.bss*)
      *(.sbss*)
      *(COMMON)
      . = ALIGN(8);
      PROVIDE(__bss_end = .);
    } > ram

    .stack ALIGN(16) (NOLOAD) :
    {
      PROVIDE(__stack_start = .);
      . += STACK_SIZE;
      . = ALIGN(16);
      PROVIDE(__stack_end = .);
    } > ram

    .dma ALIGN(8) (NOLOAD) :
    {
      PROVIDE(__dma_start = ORIGIN(dma));
      PROVIDE(__dma_end = ORIGIN(dma) + LENGTH(dma));
    } > dma

    .heap ALIGN(8) (NOLOAD) :
    {
      PROVIDE(__heap_start = ORIGIN(heap));
      PROVIDE(__heap_end = ORIGIN(heap) + LENGTH(heap));
      /* PROVIDE(__heap_end = 0x9000000008000000); /* 128MB RAM 上限 */
    } > heap

    /DISCARD/ : { *(.dynsym) }
    /DISCARD/ : { *(.dynstr*) }
    /DISCARD/ : { *(.dynamic*) }
    /DISCARD/ : { *(.plt*) }
    /DISCARD/ : { *(.interp*) }
    /DISCARD/ : { *(.gnu*) }
}
