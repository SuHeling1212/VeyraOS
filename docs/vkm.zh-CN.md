# VKM 与 AMD 移植记录

## 实验配置与信任边界

默认仍使用内建输入。Linux QEMU 实验配置需要 OpenSSL 3 和可信启动环境。私钥由签发者保管，启动端只配置受保护的 Ed25519 公钥。只签发已审查的模块。

```sh
VEYRA_VKM=1 ./build.sh
sh modules/build.sh
VEYRA_VKM_PRIVATE_KEY=/secure/key.pem sh modules/sign.sh build/queue.vkm build/input.vkm
VEYRA_DEVICES=1 VEYRA_VKM_PUBLIC_KEY=/secure/public.pem ./run.sh
```

## VKM 3

启动器先在私有目录复制镜像，再对副本验签。失败时不启动虚拟机。公钥路径和 QEMU 参数由可信宿主控制。直接启动 QEMU 可以绕过此边界。客体尚未实现验签、撤销和防降级。普通 Binary 或磁盘快照没有 EL1 执行入口。

默认加载 input 和 queue。用 `sh modules/build.sh input` 可单独重建输入驱动，重新签发后可使用同一个内核。用 `VEYRA_VKM_IMAGES=build/queue.vkm:build/input.vkm` 指定完整镜像列表，顺序不影响依赖。新增模块需提供同名 C 与 JSON 清单，格式见 [input.json](../modules/input.json)。构建及签名仍在宿主执行。运行中只能启停已经安装到启动目录的镜像。

### 格式和装载

| 头部字段（小端 u64 下标） | 内容 |
| --- | --- |
| 0–5 | 魔数 0x314d4b56、ABI 3、EM_AARCH64 183、模块 ID、版本、代码字节数 |
| 6–13 | 四组导出号与代码相对偏移。1 初始化，2 退出，3 和 4 提供服务 |
| 14–15 | 直接依赖数、保留零 |
| 16–31 | 最多 8 组提供者 ID 与最低版本，未用项填零 |

每个镜像最多 256 KiB 位置无关代码。仅接受内部相对跳转和调用重定位。导出偏移在加载时加上代码基址，导入表按声明顺序交给初始化入口。ABI 2 旧输入和队列包仍可读取。新模块遵守 [abi.h](../modules/abi.h)，退出入口必须能处理初始化中途失败。退出时设备没有完成复位必须返回失败。

内核在启动任何模块前检查重复 ID、依赖缺失、版本和环。执行拓扑排序后按序启动，卸载按逆序执行。独立启用模块会加载其传递依赖，失败时只回滚本次新启动的模块。提供者仍有消费者、存在活动调用或另一项操作占用原子门时拒绝卸载。退出失败后整个组保持隔离，保留代码及 DMA 资源，需要重启。

启动器与内核必须一起更新。启动目录从 0x4560f000 读取镜像数和各镜像的长度，签名镜像自 0x45610000 起按 4 KiB 紧密排列。镜像 ABI 2 和 3 不变。最多 63 个模块，每个最多 256 KiB 代码。目录与签名镜像仍须放入首个 2 MiB 暂存块。执行页优先使用其空闲页，容量不足时从公共物理池取得额外空闲块。每份代码仍须在一个块内连续。

该块与通用物理页池共享位图。固定元数据占 16 页，镜像占用按页取整，余下空间可分配给内核堆、进程和帧。代码从块尾寻找连续空闲页，加载时重新计算导出与导入地址。无合适连续区间时回滚。代码卸载时先撤销执行权限，再清零并归还普通 RW+XN 页。仍由 CPU0 在调度批次之间修改位图。模块目录提供 pinnedPages、codePages、peakCodePages 和 allocationFailures 计数。

输入驱动使用轮询。重启时只重新探测已绑定的端口。

### 验收

- `sh tests/vkm-host.sh` 覆盖真实打包格式、C 解析器、ABI 2 兼容、63 层依赖链、共享提供者、失败回滚、四线程 40000 轮拒卸、签名篡改、类清单、PCI 和 GPU 记账。主机测试通过，测试载荷不执行。
- 本轮用 Virel 346fbcd 检查普通和 VKM 测试入口，分别覆盖 O0–O3 和两种堆。启动与异常汇编由 LLVM 19 汇编。C 入口使用 118 个签名占位符检查调用与链接，不能用这些产物启动。实际内核和模块 C 仅通过 AArch64 前端检查。
- `sh tests/vkm.sh` 需要交叉 GCC、JDK 21、QEMU 和 OpenSSL 3。测试检查 ABI 拒绝、根权限、Binary 只读、卸载重载、QMP 按键和内核校验和。当前环境未运行目标机用例，未获得 Actions 结果。旧盘迁移、SMP、Venus 及物理 GPU 同样待验收。

## 上游与许可

- [Linux v6.12 amdgpu_drv.c](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/amd/amdgpu/amdgpu_drv.c) 的设备表将 1002:73ff 归入 DIMGREY_CAVEFISH。此 ID 不能唯一确定 RX 6600。仅使用设备编号事实。文件头有许可声明，模块另声明 GPL and additional rights。没有移入源码。
- [Mesa RADV 架构](https://docs.mesa3d.org/drivers/radv.html) 与 [移植目标目录](https://gitlab.freedesktop.org/mesa/mesa/-/tree/main/src/amd/vulkan)。计划在 EL0 替换 winsys 对 DRM/libdrm 的依赖，保留 Vulkan 和着色器编译在 EL0。只核对了架构文档，未锁定 Mesa 版本或审核具体文件。
- 基线根目录 LICENSE、LICENSE.md、LICENSE.txt、COPYING、COPYING.md 未找到。项目授权范围未确认。未引入上游寄存器、初始化、提交、着色器代码或固件。固件版本和再分发许可均待核实。
- 后续验收依次为 VKM 真机或 QEMU 输入测试、AMD 设备身份与固件、初始化、显存映射、命令提交、硬件 fence、EL0 SPIR-V 渲染。所有 AMD 硬件阶段未验证。

### 适配器活动引用

LIVE 低位按内核适配器分配。输入占位 0，独立 AMD 只读探测预留位 1。同一适配器再次进入立即失败，不同位可同时持有。释放用原子按位清除。任何活动位都会阻止图变更，包括模块退出和代码页回收。共享可变提供者的调用必须共用同一位或由提供者自己同步。异步 DMA 和 IRQ 的生命周期仍需单独跟踪。

### AMDGPU 探测模块

用 `sh modules/build.sh amdgpu` 单独构建，按上述方式签发 build/amdgpu.vkm，再把它追加到 VEYRA_VKM_IMAGES 列表。ID 3 只接受 ABI 3、无依赖。服务 3 接收内核已映射的低 ECAM 函数地址，校验 4 KiB 对齐、类型 0、显示类和 1002:73ff，返回 256 加 revision，失败为零。服务 4 接收函数地址和 BAR 号，跳过 I/O 和 64 位高半部，返回内存 BAR 总线地址或零。不得直接当作 CPU 指针。

amdCandidate 的位 0–2 保留内建候选、MSI 和 MSI-X 标志，位 3 表示模块复核身份，位 4 表示 BAR0 非零，位 8–15 为 revision。设备仍未绑定。模块没有写配置空间、加载固件或初始化图形引擎。无上游源码或固件导入。主机测试只覆盖清单、非法参数及并发保护。目标构建、设备读取和热拔插未验证。
