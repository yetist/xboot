#
# LoongArch UEFI stub using gnu-efi
#
# GNUEFI points to a gnu-efi source tree with LoongArch64 support.
#
#   GNUEFI_LOCAL=0  (default) standard crt0 + objcopy -O efi-app-loongarch64
#   GNUEFI_LOCAL=1            local crt0 + linker script + objcopy -O binary
#

CROSS_COMPILE	?= loongarch64-linux-gnu-
GNUEFI		?= /path/to/gnu-efi
GNUEFI_LOCAL	?= 0

ARCH		:= loongarch64
CC		:= $(CROSS_COMPILE)gcc
LD		:= $(CROSS_COMPILE)ld
OBJCOPY		:= $(CROSS_COMPILE)objcopy

GNUEFI_INC	:= -I$(GNUEFI)/inc -I$(GNUEFI)/inc/$(ARCH)
CFLAGS		:= -march=loongarch64 -mabi=lp64d -fPIE -ffreestanding \
		   -fshort-wchar -fno-stack-protector -O2 -mno-lsx -mno-lasx
LIBGCC		:= $(shell $(CC) -print-libgcc-file-name)

GNUEFI_LIBDIR	:= $(GNUEFI)/$(ARCH)/lib
GNUEFI_GNUDIR	:= $(GNUEFI)/$(ARCH)/gnuefi

ifeq ($(GNUEFI_LOCAL),1)
CRT0		:= $(GNUEFI_GNUDIR)/crt0-efi-$(ARCH)-local.o
LDSCRIPT	:= $(GNUEFI)/gnuefi/elf_$(ARCH)_efi_local.lds
SUBSYSTEM	:= --defsym=EFI_SUBSYSTEM=0xa
OBJCOPY_FLAGS	:= -I elf64-loongarch -O binary
else
CRT0		:= $(GNUEFI_GNUDIR)/crt0-efi-$(ARCH).o
LDSCRIPT	:= $(GNUEFI)/gnuefi/elf_$(ARCH)_efi.lds
SUBSYSTEM	:=
OBJCOPY_FLAGS	:= -O efi-app-loongarch64
endif

.PHONY: all clean gnuefi-libs

all: BOOTLOONGARCH64.EFI

gnuefi-libs:
	$(MAKE) -C $(GNUEFI) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) gnuefi

stub-gnuefi.o: stub.c ../include/xboot-efi.h
	$(CC) $(CFLAGS) $(GNUEFI_INC) -I../include -c $< -o $@

stub-gnuefi.so: stub-gnuefi.o gnuefi-libs
	$(LD) -T $(LDSCRIPT) -shared -Bsymbolic -nostdlib \
		-z common-page-size=4096 -z max-page-size=4096 \
		$(SUBSYSTEM) $(CRT0) stub-gnuefi.o \
		-L$(GNUEFI_LIBDIR) -lefi \
		-L$(GNUEFI_GNUDIR) -lgnuefi \
		$(LIBGCC) -o $@

BOOTLOONGARCH64.EFI: stub-gnuefi.so
	$(OBJCOPY) -j .text -j .sdata -j .data -j .dynamic -j .rodata \
		-j .rel -j .rela -j .rel.* -j .rela.* -j .areloc -j .reloc \
		$(OBJCOPY_FLAGS) $< $@

clean:
	rm -f stub-gnuefi.o stub-gnuefi.so BOOTLOONGARCH64.EFI
