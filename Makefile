#
# Top Makefile
#

TOPDIR = $(shell dirname $(shell pwd)/$(lastword $(MAKEFILE_LIST)))

.PHONY: all clean run debug run-vnc

all:
	@TOPDIR="$(TOPDIR)" $(MAKE) -s -C src all

clean:
	@TOPDIR="$(TOPDIR)" $(MAKE) -s -C src clean

dump:
	loongarch64-linux-gnu-objdump -d output/xboot > output/xboot.objdump

run: dump
	qemu-system-loongarch64 -m 512M -smp 4 -device ramfb -vga none -nographic -M virt -cpu max -rtc base=localtime -serial mon:stdio -kernel output/xboot

run-vnc: dump
	qemu-system-loongarch64 -m 512M -smp 4 -device ramfb -vga none -M virt -cpu max -rtc base=localtime -display vnc=:0 -serial mon:stdio -kernel output/xboot

debug: dump
	qemu-system-loongarch64 -m 512M -smp 4 -device ramfb -vga none -nographic -M virt -cpu max -rtc base=localtime -S -gdb tcp::1234,ipv4 -kernel output/xboot
