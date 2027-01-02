# VeyraOS 内核结构

VeyraOS 是运行在 ARM64 EL1 的实验性宏内核。Virel 实现对象、授权、调度与持久化策略，C 和汇编负责异常入口、映射、设备访问与模块调用。EL0 通过受检接口请求服务。下表按源码列出边界，测试状态另列。

## 启动与请求路径

1. [main.vir](../kernel/main.vir) 建立 EL1 异常向量和页表。启用 VKM 时在启动副核前检查可信启动器装入的镜像，并初始化模块。
2. Board 读取设备树，识别 CPU、总线和时钟。Bootstrap 校验根描述，Registry 创建唯一管理对象。磁盘只能恢复允许的状态，不能提供管理身份或可执行方法。
3. ObjectTree 挂载对象目录。Graph 在有可用对象盘时恢复持久关系。设备探测成功后挂载对应对象。内核类清单独立于当前设备数量。
4. Jobs 选择可运行的进程和线程，架构层切换 EL0 上下文。异常、时钟或服务请求返回 EL1，再由调度器处理。默认启动不带用户程序。
5. 对象操作通过当前执行对象、所属注册表、运行时 ID 与 Policy 校验。读取目录、取得 Binary 和执行应用是独立权限。路径别名不会授予所有权。

## 子系统和源码

| 子系统 | 主要实现 | 职责及当前边界 |
| --- | --- | --- |
| 引导与异常 | arch/arm64/boot.S、enter.S、boot.h | EL1 入口、寄存器保存、向量、GIC、定时器、CPU 启动与 EL0 返回 |
| 平台发现 | kernel/board.vir、power.vir | 解析 QEMU virt 的 FDT，提供电源控制。尚无通用 ACPI 平台 |
| 物理与虚拟内存 | arch/arm64/pages.h、regions.h、kernel_heap.h | 物理块和拆分页、缺页、映射、弹性内核堆与保留页 |
| 共享内存与显示 | arch/arm64/frames.h、kernel/memory.vir | 帧分配、授权、撤销、Surface 生命周期、共享通道 |
| 对象与权限 | kernel/objects.vir、inspection.vir | Registry、Policy、名称绑定、受检字段访问、对象回收 |
| 类型和恢复 | kernel/bootstrap.vir、schema.vir、integer.vir | 类清单、旧版本识别、有限类型恢复、精确数值 |
| 对象存储 | kernel/store.vir、graph.vir、records.vir、drivers/block.c | 对象图与根副本、世代、校验、选择和释放。无传统文件系统 |
| 进程和线程 | kernel/loader.vir、arch/arm64/virt.h | Jobs、RunQueue、DispatchSlot、进程和线程上下文、核间分派、退出回收 |
| 程序目录与 IPC | kernel/catalog.vir、channel.vir、loader.vir | 安装身份、执行授权、前台字节流、请求与应答 |
| 内核模块 | drivers/vkm.h、modules/ | 启动目录、依赖排序、导入、页权限、启停和失败隔离。详见 [VKM 3](vkm.zh-CN.md) |
| 输入与显示 | kernel/drivers.vir、drivers/peripherals.h、modules/input.c、queue.c | 串口、键鼠、VirtIO 2D。输入可选独立模块，默认仍内建 |
| 网络 | drivers/network.h、datagram.h | VirtIO 网卡及数据报路径，尚非完整 TCP/IP 协议栈 |
| PCIe 与图形 | drivers/pci.h、pci_gpu.h、venus_session.h、gpu.h | 低 ECAM 枚举、专用 BAR、Venus 和独立的 GPU 资源记账测试。尚无原生 AMD 提交后端 |

## 对象空间

| 路径 | 作用 |
| --- | --- |
| `.` | 唯一根。创建同类型的 Root 实例不获得管理权 |
| `.classes` | 63 个生产类的描述，基类 `.` 的别名为 `rootType` |
| `.system.memory` | 内存对象 |
| `.system.modules` | 启用并成功加载 VKM 时出现。仅根可调用内核内部的 setLoaded |
| `.system.modules.input.binary` | 只读代码视图。queue 同理，其他模块使用 m 加十进制 ID |
| `.devices` | serial 及随探测挂载的时钟、磁盘、输入和显示对象 |
| `.network` | 探测到对应设备时挂载 eth0 和 udp |
| `.applications`、`.processes` | 程序定义与运行实例分离 |
| `.Persistent` | 对象图挂载点，依赖对象盘 |
| `.user` | 接口对象目录，不作为全局授权主体 |

## 资源释放和故障边界

- 对象运行时 ID 与持久身份分离。进程退出时需要关闭端点、撤销映射、回收页并清理授权关系。活动选择持有的快照有独立生命周期。
- 内核驱动在 EL1 执行。W^X 约束代码页，无法隔离具有 EL1 权限的错误驱动。驱动返回失败可回滚，异常崩溃恢复尚未实现。
- 设备复位超时不得继续回收 DMA 页。当前模块使用轮询和专用队列，通用 IRQ 注销、DMA 域及 IOMMU 隔离仍待实现。
- 根清单保留旧版本读取路径，新版可升级旧盘。写回新版后旧内核可能无法识别，首次启动应使用对象盘副本。

## 验收与未完成项

主机可运行 `sh tests/vkm-host.sh` 检查类覆盖、依赖、打包、并发、签名和资源记账。目标机需运行 `sh tests/vkm.sh`、默认构建的 `python3 tests/root.py` 及 [原有回归](native.zh-CN.md)。本次未获得 QEMU 或真实 GPU 执行结果。

后续硬件验收应先完成输入重载和旧盘升级，再验证通用 BAR 分配、MSI/MSI-X 路由、DMA 映射与回收、IOMMU 和热拔出。AMD 路径目前只读识别候选设备。硬件初始化、固件授权、显存、GPUVM、队列和硬件 fence 均未验收。EL0 RADV 适配、着色器编译和离屏 SPIR-V 渲染应与 EL1 驱动独立验证。Venus、CPU 和原生 GPU 的结果分别记录。

## K4–K6 增量记录

- K4 将模块区未用页交给物理页分配器，保留单块内连续分配的限制。主机测试覆盖 10000 组位图、跨字边界分配、空间不足且位图不变。目标机测试增加 8 次重载计数检查。
- K5 每轮在分派前检查各队列长度。相差至少两条线程时，从最长队列迁一条到最短队列。按线程数衡量，不测量执行耗时。运行时仍允许从其他队列借用任务。已排队且结果尚未取走的线程禁止释放。未引入并发 GC。
- K6 主核等待清零、用户切片和队列完成时设置虚拟定时器作为唤醒后备。等待检查发现副核持续忙超过 60 秒会触发 EL1 BRK，立即数 0x701 至 0x703 标识副核。串口补充 MPIDR、SPSR、SP 和 LR。此机制只覆盖主核仍能运行的等待路径，不会强行回收副核资源，不具备自动恢复或断电持久化能力。
- 本轮 Virel 两入口、两种堆、四级优化共 16 组签名链接检查通过。启动汇编实际汇编，C 驱动未进行目标机链接和启动。SMP、看门狗触发、硬件重载和 Vulkan 回归仍需在目标环境验证。

### K7 异常诊断与 PCI 资源

异常测试逐字段校验七个 64 位值。主核 EL1h 读取保护页时，ELR 必须指向 ELF 可执行段中完整探针的第二条 LDR，LR 必须与代码段匹配。主机解析测试覆盖截断、额外字段、寄存器异常和代码损坏。VKM 工作流在每组优化和堆配置下另行启动 panic 测试。

Venus 的 PCI 传输在专用低地址窗口内按 BAR 大小对齐分配，检测窗口内重叠和越界，失败恢复配置。分配器只跟踪调用者登记的范围，尚未全总线登记固件分配的 BAR。Virel c04be9f 校验 GC 帧映射并在 ARM64 运行时二分查找，仍需独立实现并发回收。

本阶段主机 VKM、PCI 和诊断解析测试通过。八组 VKM 目标构建均在缺少 aarch64-linux-gnu-gcc 时停止，未进入 QEMU。未验证 Venus 或物理 GPU。

### K8 VKM 执行页扩展

CPU0 在调度批次之间分配模块执行页。首块用尽或碎片化后，按需取得整块空闲内存，所有者 0xfffa。页 0 保存 L3 恒等映射表，余下 511 页供多个模块使用。额外块不与普通页分配器共享，物理池按整块计费。最后一份代码退出后恢复原 RW+XN 块映射，清零页表再归还。更换描述符先清除旧映射并广播 TLB 失效，发布后再次同步。此变更替代 K4 的总执行区上限，保留单镜像 256 KiB 限制。

主机模型按实际分配逻辑跨两个额外块分配 14 份 256 KiB 代码空间，覆盖耗尽、复用、保留块跳过和逆序回收。模型只统计失效调用，未在 ARM64 上验证权限切换或 TLB。

### 原生对象构建边界

GCC 在 PCI 窗口初始化时可能合并相邻常量，生成 16 字节 `.rodata.cst16` 与 ADRP/ADD 数据重定位。当前 Virel 的 `--native-object` 仍严格限定单一 RX 代码段；在栈上逐字段进行显式标量写入避免此常量池，不改变 BAR 范围或权限，也不把任意数据段冒充可执行代码。ARM64、VKM、Venus 工作流统一使用同一个经过验收的编译器版本。通用 ELF 多段/数据重定位仍是后续独立的编译器功能。
