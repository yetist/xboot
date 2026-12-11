# LoongArch UEFI stub

这个 stub 让 xboot 通过 UEFI 启动，并使用固件提供的 GOP framebuffer
（`fb-efi`）。

## 组成

```text
BOOTLOONGARCH64.EFI   UEFI 应用，负责：
                      - 查找 GOP，选择线性 framebuffer
                      - 把 xboot.bin 加载到 0x80000000
                      - 退出 BootServices
                      - 通过 a0 把 struct xboot_efi_info 传给 xboot

xboot.bin             xboot 的 flat binary，必须链接在 0x80000000
```

## 编译

先编译 xboot：

```sh
make CROSS_COMPILE=loongarch64-linux-gnu- PLATFORM=loong64-virt
```

再编译 UEFI stub。需要一个带 LoongArch64 支持的 gnu-efi 源码树：

```sh
make -C src/arch/loong64/efi \
  GNUEFI=/path/to/gnu-efi
```

`Makefile` 把 stub 按标准 gnu-efi 应用编译：`stub.c` 使用
`efi.h`/`efilib.h` 和 `efi_main()`，链接 gnu-efi 的 `libefi.a`、
`libgnuefi.a`，由 gnu-efi 的 `entry.c` 负责 `InitializeLib()`。

默认走标准 gnu-efi 路径：

```text
crt0-efi-loongarch64.o
elf_loongarch64_efi.lds
objcopy -O efi-app-loongarch64
```

如果 binutils 没有 `efi-app-loongarch64`，或者想显式使用 local 路径：

```sh
make -C src/arch/loong64/efi \
  GNUEFI=/path/to/gnu-efi GNUEFI_LOCAL=1
```

local 路径使用：

```text
crt0-efi-loongarch64-local.o
elf_loongarch64_efi_local.lds
--defsym=EFI_SUBSYSTEM=0xa
objcopy -I elf64-loongarch -O binary
```

`Makefile` 会在需要时调用 gnu-efi 自己的构建系统：

```sh
make -C $(GNUEFI) ARCH=loongarch64 CROSS_COMPILE=... gnuefi
```

注意：

- gnu-efi 的 `reloc_loongarch64.c` 只处理 `R_LARCH_RELATIVE`。
  当前 stub + libefi 只产生 `R_LARCH_RELATIVE`，已验证可用。
- 标准路径不需要 `-I elf64-loongarch`；local 路径显式加了。

## 制作启动盘

把两个文件放到 FAT 分区的 `EFI/BOOT/`：

```text
EFI/BOOT/BOOTLOONGARCH64.EFI
EFI/BOOT/xboot.bin
```

例如：

```sh
mkdir -p /tmp/esp/EFI/BOOT
cp src/arch/loong64/efi/BOOTLOONGARCH64.EFI /tmp/esp/EFI/BOOT/
cp output/xboot.bin /tmp/esp/EFI/BOOT/
```

## QEMU 验证

使用 EDK2 LoongArch 固件，并加 `-device ramfb` 获得线性 GOP：

```sh
qemu-system-loongarch64 -M virt -m 512M -smp 4 \
  -bios /usr/share/edk2/loongarch64/QEMU_CODE.fd \
  -device ramfb,id=ramfb0 \
  -drive file=fat:rw:/tmp/esp,format=raw,media=disk \
  -serial mon:stdio
```

注意：

- `-device ramfb` 在 EDK2 下提供线性 GOP（800x600，BGRX），efifb 可以直接使用。
- stub 会在 0x80000000 处 `AllocatePages` 256MB，因此 QEMU 至少需要
  `-m 512M`（高地址别名窗口 256MB）。
- 如果没有加 `-device ramfb`，或者固件没有线性 GOP，stub 会直接报错退出。

## 截图

```text
(qemu) screendump /tmp/xboot.ppm -f ppm ramfb0
```

`fb-efi` 会直接写固件 GOP 的 framebuffer，截图应显示 xboot UI。
