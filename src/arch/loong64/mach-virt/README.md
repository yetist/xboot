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

## 未覆盖

- PCIe 及其上的 virtio 设备（块设备、网络、输入等）
- RTC alarm（xboot RTC 框架目前只有读写时间）
- watchdog、DMA 控制器等 QEMU virt 上没有对应 xboot 框架的设备
