# 树莓派 ARM64 与 V3D 移植（第一阶段）

当前默认 `build.sh` 仍为 QEMU virt 的完整 VeyraOS 内核。树莓派使用独立的早期内核入口。这不是已完成的真机操作系统，不包含调度器、对象盘、完整驱动、GPU 队列或 Vulkan 渲染。

| 平台 | CPU | GPU | 本阶段能力 |
|---|---|---|---|
| Raspberry Pi 4B / BCM2711 | Cortex-A72 | VideoCore VI / V3D 4.2 | QEMU raspi4b 真实运行 Virel Registry/ACL；从固件 FDT 获取 GPU 资源 |
| Raspberry Pi 5 / BCM2712 | Cortex-A76 | VideoCore VII / V3D 7.1 | 真实官方 FDT 资源解析通过；尚无 Pi5 启动器、MMIO 或真机验证 |

## 运行

安装 JDK 21、AArch64 GNU 交叉工具链、QEMU 9.0 或更新且支持 raspi4b 的版本，使用相邻 Virel c04be9f 或设置 VIRELC。

```sh
./tools/build-raspi4.sh
./tools/run-raspi4.sh /path/to/bcm2711-rpi-4-b.dtb
# 或自动验收
python3 tests/raspi4.py /path/to/bcm2711-rpi-4-b.dtb
```

输出 `build/raspi4/kernel8.img` 是地址 0x80000 的原生 ARM64 引导镜像，其内部 payload 是实际 Virel 编译的早期内核，不是 Linux 进程。引导器接收 x0 的 FDT 指针，从 EL2 进入 EL1 或接受已有 EL1，暂时停放其他核。解析 firmware memory 与保留区域，确认 0x20000000–0x25400000 物理区域可用；不使用 QEMU 未通过 FDT 宣告的内存。建立虚拟 ABI 到物理 RAM 的映射、栈保护、RO+XN FDT、RX 代码和 RW+XN 堆；仅将 PL011 0xfe201000 映射至原有运行时 UART 虚拟地址。执行实际 Registry、ObjectTree 与 ACL 测试并挂载只读 V3D 候选描述，不启动生产调度器。没有 GPU MMIO 映射、DMA、时钟或电源修改。

物理 Pi 4 固件镜像加载方式、GPIO 串口配置和可用 RAM 仍需实板验证，不要将此阶段描述为可替换整个 Raspberry Pi OS 的固件。Pi 5 的启动地址、调试 UART、RP1 和中断控制器需要单独移植，不能使用 Pi 4 镜像冒充。

## GPU 资源解析

`drivers/v3d_fdt.h` 是独立于 CPU 平台的有界 FDT 解析代码。它检查 compatible、reg-names、reg 完整性、多级总线 ranges、64 位地址、溢出、重叠、启用状态和 IRQ/clock/power 描述。不能以设备树节点是否存在推断 GPU 已上电。

实际官方固件 DTB（revision 见 Raspberry Pi ARM64 工作流）所获物理地址：

| | Pi 4 | Pi 5 |
|---|---|---|
| hub | 0xfec00000 | 0x1002000000 |
| core0 | 0xfec04000 | 0x1002008000 |
| sms | 无 | 0x1002030800 |

默认基础 DTB 的 V3D 节点是 disabled；正常 Raspberry Pi OS 由固件的图形 overlay 启用。测试通过 fdtput 修改副本验证 enabled 解析，QEMU 中也只验证设备描述发现，不模拟 GPU 成功。本阶段无上游代码或固件复制进仓库，测试运行时从指定上游提交获取两份真实 DTB，并校验 SHA256。许可和固件授权需在实际移植任何源代码或固件前逐项审核。

## 接下来必须实现

1. 树莓派完整平台启动：GIC-400 和 timer、SMP、设备发现、中断、DMA、SD/USB 存储，迁移现有调度器和对象盘。Pi 5 单独处理 BCM2712/RP1。
2. V3D 内核模块：使用已验证的窗口和硬件代际，先做可信 clock/power/reset 管理及 MMIO 映射，再读取真实 HUB/CORE identity；不能在未上电或未绑定时访问寄存器。
3. 支持 V3D 物理页/DMA/GPUVM、IRQ、安全的作业队列和 fence，通过原生完成 IRQ 验证。Pi 4 和 Pi 5 共用对象/作业 API，硬件差异留在后端。
4. 通过 [Mesa V3D 文档](https://docs.mesa3d.org/drivers/v3d.html) 和开源 V3DV 用户态驱动适配原生 GPU ioctl/对象 API；VC4 HDMI/HVS 扫描输出与 V3D 渲染独立。目标是脱离宿主 Vulkan，分别在真实 Pi 4 和 Pi 5 执行 SPIR-V 三角形并读回像素。

参考：[Raspberry Pi 处理器](https://www.raspberrypi.com/documentation/computers/processors.html)、[QEMU Raspberry Pi 机器](https://www.qemu.org/docs/master/system/arm/raspi.html)、[官方固件设备树](https://github.com/raspberrypi/firmware/tree/5ae53961ff9a22870b45df22d8461469aedc939f/boot)。
