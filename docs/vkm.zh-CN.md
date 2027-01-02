# VKM 与 AMD 移植记录

## 实验配置与信任边界

默认仍使用内建输入。Linux QEMU 实验配置需要 OpenSSL 3 和可信启动环境。私钥由签发者保管，启动端只配置受保护的 Ed25519 公钥。只签发已审查的模块。

```sh
VEYRA_VKM=1 ./build.sh
sh modules/build.sh
VEYRA_VKM_PRIVATE_KEY=/secure/key.pem sh modules/sign.sh build/queue.vkm build/input.vkm
VEYRA_DEVICES=1 VEYRA_VKM_PUBLIC_KEY=/secure/public.pem ./run.sh
```

启动器在私有临时目录验签两个镜像的快照，任一缺失或验签失败即中止。直接启动 QEMU 可绕过此宿主信任边界，尚无客体内签名验证、撤销或防降级机制。没有向 EL0 开放加载入口。根对象在 .system.modules 下登记 queue 和 input。镜像仍由宿主装入，未接入持久化 Binary。

ABI 2 使用 AAPCS64。14 个小端 u64 依次为 magic、版本、机器、模块号、依赖号、代码长度、四组导出 ID 和相对偏移。queue 为模块 2，提供 bind 和 post。input 为模块 1，依赖 2，通过第三、第四入口 probe 和 event 接收提供者函数指针。前两个入口均为 init 和 exit。所有模块必须使用位置无关的单页代码。仅支持这两个槽位及固定依赖关系，尚无通用 ELF 导入或任意依赖图。

从 0x45600000 预留 2 MiB，代码页分别位于偏移 0x1000 和 0x3000。加载器执行 RW+XN 到 RO+X 的权限切换。全局原子状态串行化非重入队列和加载卸载。启动失败逆序回滚，退出超时隔离整个模块组，保留 DMA 页。输入设备轮询，不注册 IRQ。

## 验收

- ABI 2 更新后主机 UBSan 通过格式、PCI、GPU 记账和生命周期测试。四线程在活动引用期间进行了 40000 轮加载和卸载拒绝检查。签名快照、篡改与依赖缺失测试通过。libclang 19 AArch64 前端解析内核 C 和两个模块通过，未生成目标机可执行文件。
- 专项测试重新绑定后通过 QMP 发送 A 键，等待内核读到 EV_KEY 按下值。该测试尚未运行。
- 以下编译矩阵为 ABI 1 历史记录。

- 主机 GCC 生成汇编通过 O0–O3 × 两种堆 × 模块开关。仅验证 C 编译阶段，未汇编 ARM64 指令。三个主机测试 vkm-format、pci、gpu-accounting 在 UBSan 下通过。PCI 配置字节和队列序号仅是边界测试数据。
- sh tests/vkm.sh 在测试构建中检查错误 ABI、活动引用拒卸、两台输入设备复位和重新绑定及内核校验和。工作流使用 8 种配置。本轮环境无交叉 GCC、QEMU、PCI 直通和可见 GPU，未得到 Actions 运行记录。目标机启动、真实输入事件、卸载重载、Vulkan 回归均未验收。
- PCI 仅遍历已有桥和多功能设备，识别 MSI/MSI-X 能力，校验 BAR 子区间。未实现通用 BAR 分配、IRQ 路由、DMA 映射或 IOMMU。发现 AMD 候选时避免现有专用 Venus BAR 分配器覆盖未知资源，因此混合 PCI 配置不启用该分配器。gpu.h 仅提供单队列私有分区的资源记账，未接硬件。

## 上游与许可

- [Linux v6.12 amdgpu_drv.c](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/amd/amdgpu/amdgpu_drv.c) 的设备表将 1002:73ff 归入 DIMGREY_CAVEFISH。此 ID 不能唯一确定 RX 6600。仅使用设备编号事实。文件头有许可声明，模块另声明 GPL and additional rights。没有移入源码。
- [Mesa RADV 架构](https://docs.mesa3d.org/drivers/radv.html) 与 [移植目标目录](https://gitlab.freedesktop.org/mesa/mesa/-/tree/main/src/amd/vulkan)。计划在 EL0 替换 winsys 对 DRM/libdrm 的依赖，保留 Vulkan 和着色器编译在 EL0。只核对了架构文档，未锁定 Mesa 版本或审核具体文件。
- 基线根目录 LICENSE、LICENSE.md、LICENSE.txt、COPYING、COPYING.md 未找到。项目授权范围未确认。未引入上游寄存器、初始化、提交、着色器代码或固件。固件版本和再分发许可均待核实。
- 后续验收依次为 VKM 真机或 QEMU 输入测试、AMD 设备身份与固件、初始化、显存映射、命令提交、硬件 fence、EL0 SPIR-V 渲染。所有 AMD 硬件阶段未验证。
