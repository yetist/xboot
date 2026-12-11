# README

## 编译

```
$ make CROSS_COMPILE=loongarch64-linux-gnu- PLATFORM=loong64-virt
```

## 运行（串口控制台）

```
$ qemu-system-loongarch64 -m 512M -smp 4 -M virt -cpu max \
    -nographic -serial mon:stdio -kernel output/xboot
```

## 运行（VNC 图形界面）

QEMU virt 通过 `ramfb` 提供 framebuffer，xboot 的 UI 可以直接显示：

```
$ qemu-system-loongarch64 -m 512M -smp 4 -M virt -cpu max \
    -device ramfb -display vnc=:0 -serial mon:stdio -kernel output/xboot
```

然后用 VNC 客户端连接 `127.0.0.1:5900`。

也可以不打开窗口，用 QEMU monitor 截图：

```
$ qemu-system-loongarch64 -m 512M -smp 4 -M virt -cpu max \
    -device ramfb,id=ramfb0 -display none -serial mon:stdio \
    -kernel output/xboot
(qemu) screendump /tmp/xboot.ppm -f ppm ramfb0
```

`ramfb` 是可选的；如果不加 `-device ramfb`，framebuffer 驱动会 probe 失败，
系统仍然可以通过串口正常启动。

## 已验证功能

- 1~4 核 SMP，从核通过 Loongson IPI mailbox 启动
- CPUINTC、EIOINTC、LS7A PCH PIC 级联中断
- UART0~3，UART0 控制台使用接收中断和环形缓冲区
- 100MHz 常量定时器、clocksource/clockevent
- LS7A RTC 读写
- GED 关机/重启
- FPU 上下文、setjmp/longjmp、fcontext 保存恢复
- ramfb framebuffer 与 xboot UI
- UEFI 启动 + 固件 GOP framebuffer（`fb-efi`）

## UEFI 启动

`src/arch/loong64/efi/` 提供了一个 UEFI stub，可以从 EDK2 固件启动
xboot，并把固件 GOP 的线性 framebuffer 交给 `fb-efi` 使用。

需要带 LoongArch64 支持的 gnu-efi：

```sh
make -C src/arch/loong64/efi \
  GNUEFI=/path/to/gnu-efi
```

默认使用标准 `efi-app-loongarch64` 路径；binutils 较旧时加
`GNUEFI_LOCAL=1` 使用 local crt0/lds。

详细步骤和 QEMU EDK2 验证命令见
[`src/arch/loong64/efi/README.md`](../../efi/README.md)。
