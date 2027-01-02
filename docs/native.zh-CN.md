# 原生应用架构及验收

基线为 VeyraOS c0cb7da 和 Virel fa5cda5。构建本版使用 Virel 346fbcd。对旧盘操作前请备份，当前内核识别旧清单并升级副本。

## 边界

- kernel 负责对象、授权、调度、存储和系统调用。arch/arm64 负责启动、隔离、页和上下文。drivers 提供 VirtIO 和板级能力。
- 根类名和第一个实例的路径都是点。具体启动类型仍为 Root，继承 System，最终继承点。权限检查对比注册表自己的唯一根实例。第二个 Root 实例、路径别名、继承关系均不能获取全局权限。
- 旧 Terminal、求值 AST 和 280 至 283 服务已去掉。旧磁盘清单中的名字仅用于识别。EL0 间通用 ByteStream 和前台 UART 字节保留。所有应用均独立编译，普通构建不依赖 examples 或 sdk，也不链接自检程序。自检任务及其调度器位于 tests/selftest；只有显式测试构建才注入，run.sh 要求显式测试模式。旧启动自检创建的 Workspace、Clock、Network、UDP 路径以及 Docs.Note/Docs.Keep 不再由生产启动生成。已有对象盘的合法数据不删除。
- Registry 根据实际持有者遍历后代。转移前检查祖先链。删除前保存注册表、绑定、普通引用和 ACL，成功提交后销毁身份。持久记录删除先等待异步写完成，移除后代的全部持久路径，再同步写图。提交失败恢复暂存状态。当前依赖 EL1 串行派发。全表扫描成本、空路径前缀清理、断电和最终刷盘返回失败时的恢复仍需专项测试。
- Application 定义与 ImageRef 二进制分离。读取、修改可由 setApplicationAccess 分别授予，执行由 setExecute 控制。Process 是实例，Thread 是线程。源码无需安装。运行实例未退出时拒绝卸载。卸载删除定义和关联映像对象，保留磁盘槽位字节。

## 配置

对已用 tools/install.py 写入的测试盘设置 VEYRA_DISK。使用 VEYRA_CATALOG=install:worker:1 ./build.sh 构建专用维护镜像，运行 ./run.sh 直到 catalog committed，再停止虚拟机。用 VEYRA_CATALOG=remove:worker 做卸载。维护镜像会在每次启动尝试同一操作，不能部署为常驻内核。正常启动前重新构建。用 VEYRA_INIT_SLOT 指定主程序，VEYRA_INIT_NAMED_GRANTS 指定逗号分隔的可执行名称。编译时固定安装身份。

## SDK

- devices.vir 提供 keyboard、mouse、displaySize、uptimeMillis、clockSeconds 和可读设备查找。原始输入要求显示租约。graphics 中保留旧方法。窗口客户只读取 routedKeyboard 和 routedMouse。
- objects.vir 的 child 返回可见路径边，格式为十进制 OID、点和绑定名。field 的索引 0 至 4 对应类型、名称、版本、访问级别和持久标记。每次查询重新检查权限。启动时的检查器授权仅含根和指定分支、设备及类描述符的读取，不包含全局管理权。
- graphics.vir 的 Surface 提供裁剪矩形、线段、位图、填充、像素、授权合成、路由、present 和 close。共享区仍为每像素 64 位，扫描缓冲为 32 位。驱动先校验颜色，仅复制变化像素，并向设备提交变化包围矩形。每帧仍需扫描。上限 400×256，尚无动态模式选择。
- ui.vir 提供 5×7 字体，按 Unicode 码点读取，字库限拉丁字母、数字和少量符号，缺字显示问号。检查器提供列表和详情布局，尚无通用窗口控件库。applications.vir 提供 next、name、launch、pause、resume、status、stop、nextProcess。
- 未提供独立终端、通用 GPU 或块存储 SDK。键鼠和显存受内核控制，应用不获得物理地址。

## 验收记录

JDK 与交叉编译工具在构建宿主运行。QEMU 10.0.13 ARM64 virt、Cortex-A57、GICv3，普通测试默认 512 MiB。以下命令从仓库根目录依次运行，各自会改写 build。

| 测试 | 实测 |
|---|---|
| VEYRA_TEST_ARENA=1 ./build.sh 后运行 python3 tests/boot.py | 级联删除、显式保留、循环拒绝、第二个 Root 无特权、读写执行分离、旧控制命令无应答 |
| ./build.sh 后运行 python3 tests/root.py | 61 个生产类，冷启动、副本修复、拒绝无效根 |
| python3 tests/graph.py | 后代及别名删除、重启、旧标签、精确分数、UTF-8、损坏快照回退 |
| python3 tests/named_lifecycle.py | 四次启动，安装、双实例暂停恢复和停止、卸载、重启后空目录 |
| tests 下的 launch_oom.py、retire_oom.py、exit_oom.py | 四核 320 MiB，实际分配失败、重试和退出回收，非内核堆页归零 |
| python3 tests/surface_native.py | 320 MiB，隔离、分配失败回滚、退出释放 |
| OPT=0 至 3 分别运行 python3 tests/inspector.py | 四核，八帧 QMP 抓图，每帧 PPM 307215 字节。键盘选择、进入、返回、鼠标移动、点击、滚动、Esc 退出 |
| python3 tests/venus_probe.py | PCI BAR、Venus capset 4、回复 blob 映射、真实 Vulkan 版本响应及资源回收 |
| python3 tests/vulkan_device.py | 独立 EL0 应用创建真实实例、物理设备、逻辑设备和图形队列 |
| python3 tests/vulkan_triangle.py | SPIR-V 顶点/片元着色器，离屏 64×64；实际读回 1152 个绿色像素及 2944 个黑色像素，验证中点、角点及资源销毁 |

## Vulkan 初始支持

默认采用无需 Vulkan 的 VirtIO-GPU 2D/CPU 图形路径。设置 `VEYRA_DEVICES=1 VEYRA_VENUS=1` 请求现代 VirtIO-GPU PCI Venus 设备；若 QEMU 未提供该属性，启动脚本明确退回 CPU scanout。若宿主 GL 初始化失败，改用默认 2D 启动，不隐式重复运行已经启动的内核。PCI FDT 发现、BAR 和 shared memory capability 校验、HOST3D blob 映射均由内核完成，所有物理映射限制在 EL1，资源关闭前取消映射并失效 TLB。

`sdk/vulkan.vir` 是独立用户态的初始 Venus 客户端，不是完整 Vulkan ICD。它将标准 Vulkan 操作编码为 Venus 协议，并通过已授权的图形进程专属 syscall 340–347 跨过 EL0/EL1；普通进程无该权限。没有在内核放入着色器、应用程序或解释器。提供实例、设备、队列、图像、内存、缓冲区、着色器、渲染管线、命令缓冲区、同步、GPU→CPU 读回和销毁。回复来自真实 host-visible 内存，不用栅栏本身冒充 Vulkan 成功。传输每次最多 495 个 32 位字，当前只支持一个独占的图形进程和最多 2 MiB 的导出缓冲区。

本地验证使用 QEMU 10.0.13、virglrenderer 1.1.0 和 Mesa Lavapipe，宿主没有物理 DRM GPU 节点，Vulkan API 响应为 1.3.309。CPU 后端软件执行 Vulkan，不代表物理 GPU 加速；没有验证原生 ARM GPU 驱动、Vulkan WSI/交换链或完整 Khronos CTS。离屏渲染读回与桌面合成/显示是不同路径。

复现环境：Debian trixie，安装 qemu-system-arm、qemu-system-gui、virgl-server、Mesa Vulkan 驱动、libvulkan1、libegl1、libegl-mesa0、libgl1、libglx-mesa0、libgbm1、libgl1-mesa-dri、glslang-tools、AArch64 GCC、JDK 21；设 `SDL_VIDEODRIVER=offscreen EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json RENDER_SERVER_EXEC_PATH=/usr/libexec/virgl_render_server`，依序运行上述三个测试。独立 Venus CI 验证软件 Vulkan；普通 ARM64 CI 继续测试 CPU 图形、真实合成和其他回归。

## 回归测试的专用驱动

生产构建不包含旧的交互命令、终端或解释器。旧的回归用例改为由宿主 Python 测试代码发送有长度限制、明确操作码的二进制记录；仅在 `VEYRA_TEST_FIXTURE=1 ./build.sh` 时，将 tests/fixture.vir 链入专用验收镜像。run.sh 拒绝在未显式进入测试模式时启动该镜像。测试镜像直接执行真实调度、授权、设备、持久化和对象操作，不模拟输出，不部署为常驻系统。普通启动测试额外验证测试控制数据在生产镜像中没有响应。

删除的 REPL 专属功能不会重新引入。原算术/字符串/集合/分支/递归、失败隔离、对象访问权限及 UTF-8 数据覆盖已经迁移为真正编译并运行的 EL0 程序；旧的终端 ABI 280–283 必须拒绝调用。图形合成和多应用启动测试不再引用已删除的终端模块。

## 普通命名应用部署

默认内核不依赖应用镜像，也不预建数字槽位的应用定义。现有编译时 init 绑定仍保留为旧测试/维护接口，普通启动可从受控离线配置的对象盘读取持久启动定义，不需要编译时注入。调用：
```sh
python3 tools/deploy.py objects.raw install manager manager.bin
python3 tools/deploy.py objects.raw install worker worker.bin
python3 tools/deploy.py objects.raw boot manager --catalog --grant worker
./build.sh
VEYRA_DISK=objects.raw ./run.sh
```
只有明确配置的启动定义才自动运行。可选 `--graphics`、`--inspect`、`--foreground` 单独赋予范围有限的权限；没有隐含 root。boot policy 通过新旧两代兼容的 catalog 清单固定名称、实际 slot 与 installation ID；旧目录仍能读取，替换或移除后旧 pin 不得启动或授权给新代码。离线工具先刷新机器码、再发布映像头、最后提交目录，遇到非空旧头不会覆盖；仅用于停止的磁盘，`--reserve` 显式预留稀疏空安装容量。

SDK `applications.find`、`launchNamed`、`install(label,bytes)`、`replace(label,bytes)` 不暴露数字槽位。运行时需要目录管理权限才能安装/更新；自动扫描已经预留的空 backing slot，先完成全部写入和 CRC/flush 再提交目录。替换必须等待旧实例退出，新定义不继承执行权。普通执行发现仅返回有明确 execute 授权的定义。原低层 slot 接口仍兼容测试及已有客户端。卸载未物理擦除二进制，不能自动复用旧非空 slot。容量耗尽时返回失败，不覆盖。

## 运行时应用管理及删除事务

受信任启动配置 `VEYRA_INIT_CATALOG_ADMIN=1` 仅为经过安装 ID 校验的启动进程授予应用目录的管理权限，非根权限，也不隐含执行权。普通应用不能管理目录。SDK applications 提供 register、lookup、update、uninstall、grantExecution，以及 beginUpload / appendUpload / finishUpload / abortUpload 和 upload。上传要求已经预留的空安装槽、合法长度和非零安装 ID；载荷按块写入，完成 CRC32 计算并刷新后才写 VPA1 头。头未发布的中断上传无法执行，不覆盖已有镜像。目录登记失败可能留下完整但未登记的 Binary，可通过显式 register 重试；卸载和更新不抹除旧镜像字节。更新需要旧程序全部退出，生成新定义身份，不继承旧代码的执行授权。目录登记及更新校验真实代码 CRC。

Graph 删除一次准备所有实际拥有的后代和只因这些路径存在的空前缀，失败时恢复路径、目录映射、授权和对象身份。原有共享前缀与其他所有者的数据不被删除。块设备在提交头之前失败可回滚；头写入或最终刷新失败的结果可能不确定，现停止后续持久写入，要求重新挂载，避免在不确定的代上继续修改。异步图写入同样识别不确定状态。

本地 O2 实际执行 tests/catalog_runtime.py：两个冷启动，在同一正常内核中完成拒绝越权、安装、暂停中的实例拒绝更新、执行授权分离、更新、卸载、实际 ARM64 机器码跨块上传及重启后的执行。tests/graph_delete.py：真正写入对象盘，注入头发布之前的失败和头发布之后的刷新失败，并由宿主强制停止 QEMU、重新挂载，核对旧代与完整删除代、保留的数据、路径清理和拒绝不确定状态的进一步写入。此测试不表示对物理磁盘固件失效进行了实机验证。
