# 原生应用架构及验收

基线为 VeyraOS c0cb7da 和 Virel fa5cda5。构建本版使用 Virel 346fbcd。对旧盘操作前请备份，当前内核识别旧清单并升级副本。

## 边界

- kernel 负责对象、授权、调度、存储和系统调用。arch/arm64 负责启动、隔离、页和上下文。drivers 提供 VirtIO 和板级能力。
- 根类名和第一个实例的路径都是点。具体启动类型仍为 Root，继承 System，最终继承点。权限检查对比注册表自己的唯一根实例。第二个 Root 实例、路径别名、继承关系均不能获取全局权限。
- 旧 Terminal、求值 AST 和 280 至 283 服务已去掉。旧磁盘清单中的名字仅用于识别。EL0 间通用 ByteStream 和前台 UART 字节保留。所有应用均独立编译，普通构建不依赖 applications 或 sdk。自检任务 tasks/client.vir 仍随内核构建。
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
| ./build.sh 后运行 python3 tests/root.py | 64 个类，冷启动、副本修复、拒绝无效根 |
| python3 tests/graph.py | 后代及别名删除、重启、旧标签、精确分数、UTF-8、损坏快照回退 |
| python3 tests/named_lifecycle.py | 四次启动，安装、双实例暂停恢复和停止、卸载、重启后空目录 |
| tests 下的 launch_oom.py、retire_oom.py、exit_oom.py | 四核 320 MiB，实际分配失败、重试和退出回收，非内核堆页归零 |
| python3 tests/surface_native.py | 320 MiB，隔离、分配失败回滚、退出释放 |
| OPT=0 至 3 分别运行 python3 tests/inspector.py | 四核，八帧 QMP 抓图，每帧 PPM 307215 字节。键盘选择、进入、返回、鼠标移动、点击、滚动、Esc 退出 |
| python3 tests/venus_probe.py | 宿主启用 SDL offscreen、GL、virglrenderer 1.1.0、virgl_render_server 和 Mesa 25.0.7 llvmpipe。探测收到栅栏并释放资源 |

默认使用 VirtIO-GPU 2D。设置 VEYRA_VENUS=1 才请求 GL 设备，需能启动带 blob、venus、hostmem 的 QEMU。测试宿主无 DRM 节点，egl-headless 失败。使用 SDL_VIDEODRIVER=offscreen、EGL_PLATFORM=surfaceless、LIBGL_ALWAYS_SOFTWARE=1 和宿主的 Lavapipe ICD 完成传输测试。设备能力协商、查询 capset 4、上下文、HOST3D 回复 blob、提交版本请求和栅栏均有控制队列应答。协议参考 Mesa Venus、virglrenderer 1.1.0 的 venus-protocol 及 VirtIO GPU UAPI。

尚未从客户机映射并读取回复，也没有 Vulkan 设备、着色器、三角形或 Virel Vulkan 绑定。GL 设备的 QMP screendump 返回 no surface。软件 Vulkan 宿主不能证明客户机支持 Vulkan。GL 模式失败需换回默认 2D 设备，尚无自动重启切换。

上述结果仅覆盖列出的测试。旧 CI 中依赖串口控制协议的网络、堆、进程、合成等脚本仍需迁移，不能视为完整回归通过。

## 回归测试的专用驱动

生产构建不包含旧的交互命令、终端或解释器。旧的回归用例改为由宿主 Python 测试代码发送有长度限制、明确操作码的二进制记录；仅在 `VEYRA_TEST_FIXTURE=1 ./build.sh` 时，将 tests/fixture.vir 链入专用验收镜像。run.sh 拒绝在未显式进入测试模式时启动该镜像。测试镜像直接执行真实调度、授权、设备、持久化和对象操作，不模拟输出，不部署为常驻系统。普通启动测试额外验证测试控制数据在生产镜像中没有响应。

删除的 REPL 专属功能不会重新引入。原算术/字符串/集合/分支/递归、失败隔离、对象访问权限及 UTF-8 数据覆盖已经迁移为真正编译并运行的 EL0 程序；旧的终端 ABI 280–283 必须拒绝调用。图形合成和多应用启动测试不再引用已删除的终端模块。
