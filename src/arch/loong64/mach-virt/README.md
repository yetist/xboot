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
