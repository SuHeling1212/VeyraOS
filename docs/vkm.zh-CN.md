# VKM 与 AMD 移植记录

基线 df06ebe。默认保留内建输入、CPU 显示及 Venus。实验配置仅面向 QEMU virt。构建与启动命令如下。

```sh
VEYRA_VKM=1 ./build.sh
sh modules/build.sh
VEYRA_DEVICES=1 VEYRA_TRUSTED_INPUT=build/input.vkm ./run.sh
```

内核与模块可独立构建。install.py 从 ELF 导出目录和 .text 安装启动镜像，不使用客体文件系统。只有控制虚拟机启动参数的可信操作者才能指定镜像。镜像没有签名验证，禁止装入不可信代码。没有 EL0 模块管理调用。启动时由根对象绑定 .system.modules.input。描述对象与原始代码分离，尚未接入持久化 Binary 对象。当前仅有一个槽位，依赖固定为常驻 virtio-mmio ABI 1，不支持模块间依赖图。

ABI 1 使用 AAPCS64 整数寄存器，禁用 SIMD。14 个小端 u64 依次为 magic、版本、机器、模块号、依赖版本、代码字节数、四组导出 ID 和相对偏移。1/2 为无参初始化和退出，3/4 分别接收 MMIO 地址和输入种类，返回 u64。只接受位置无关单页代码，内部相对分支由独立链接器处理。加载器重定位导出表，未实现外部 ELF 导入。预留 0x45600000 起一个 2 MiB 区块，代码页在 RW+XN 与 RO+X 之间切换。单调用引用串行化队列，卸载前抢占空闲状态。驱动轮询，不注册中断。重置超时隔离槽位，不回收 DMA 页。未验证 SMP 竞争和 DMA 超时注入。

## 验收

- 主机 GCC 生成汇编通过 O0–O3 × 两种堆 × 模块开关。仅验证 C 编译阶段，未汇编 ARM64 指令。三个主机测试 vkm-format、pci、gpu-accounting 在 UBSan 下通过。PCI 配置字节和队列序号仅是边界测试数据。
- sh tests/vkm.sh 在测试构建中检查错误 ABI、活动引用拒卸、两台输入设备复位和重新绑定及内核校验和。工作流使用 8 种配置。本轮环境无交叉 GCC、QEMU、PCI 直通和可见 GPU，未得到 Actions 运行记录。目标机启动、真实输入事件、卸载重载、Vulkan 回归均未验收。
- PCI 仅遍历已有桥和多功能设备，识别 MSI/MSI-X 能力，校验 BAR 子区间。未实现通用 BAR 分配、IRQ 路由、DMA 映射或 IOMMU。发现 AMD 候选时避免现有专用 Venus BAR 分配器覆盖未知资源，因此混合 PCI 配置不启用该分配器。gpu.h 仅提供单队列私有分区的资源记账，未接硬件。

## 上游与许可

- [Linux v6.12 amdgpu_drv.c](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/amd/amdgpu/amdgpu_drv.c) 的设备表将 1002:73ff 归入 DIMGREY_CAVEFISH。此 ID 不能唯一确定 RX 6600。仅使用设备编号事实。文件头有许可声明，模块另声明 GPL and additional rights。没有移入源码。
- [Mesa RADV 架构](https://docs.mesa3d.org/drivers/radv.html) 与 [移植目标目录](https://gitlab.freedesktop.org/mesa/mesa/-/tree/main/src/amd/vulkan)。计划在 EL0 替换 winsys 对 DRM/libdrm 的依赖，保留 Vulkan 和着色器编译在 EL0。只核对了架构文档，未锁定 Mesa 版本或审核具体文件。
- 基线根目录 LICENSE、LICENSE.md、LICENSE.txt、COPYING、COPYING.md 未找到。项目授权范围未确认。未引入上游寄存器、初始化、提交、着色器代码或固件。固件版本和再分发许可均待核实。
- 后续验收依次为 VKM 真机或 QEMU 输入测试、AMD 设备身份与固件、初始化、显存映射、命令提交、硬件 fence、EL0 SPIR-V 渲染。所有 AMD 硬件阶段未验证。
