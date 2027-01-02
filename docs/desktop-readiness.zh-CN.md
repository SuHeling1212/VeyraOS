> 历史评估。当前状态见 [原生应用架构](native.zh-CN.md)。

# VeyraOS 桌面开发入口

## 当前目标

完成一个能够在普通用户态编写桌面与窗口管理器的基础系统，而不是在内核里直接绘制一个假桌面。桌面本身仍待实现。

## 应用所用的三个 Virel 模块

| 模块 | 主要接口 | 作用 |
| --- | --- | --- |
| `sdk/graphics.vir` | Surface、pixel、fill、present、share、nextClient、blit、route | 创建私有画布、合成同意共享的应用、向客户端转发输入 |
| `sdk/terminal.vir` | Session、execute、close | 创建进程拥有的 Terminal 对象，直接在运行中的 VeyraOS 解释 Virel 子集 |
| `sdk/applications.vir` | next、name、launch、status、pause、resume、stop | 枚举获准执行的具名应用，启动独立实例，并管理自己启动的进程 |

把模块复制到应用项目入口目录，使用 `import "graphics.vir"` 等语句。应用通过 Virel ARM64 EL0 目标编译，得到可独立装载的 VPA1 镜像。应用无需知道物理地址、VirtIO寄存器、共享页编号或系统调用号。

## 桌面启动

1. 编译普通EL0窗口管理器和客户端，而非把它们链接进内核。
2. 用 `tools/install.py` 将镜像写入测试对象盘（输出安装 ID）；根终端用 `install <名称> <安装槽> <安装ID>` 注册客户端。Application 和只读代码 Binary 独立，并可跨重启恢复。
3. 通过受信任的启动配置绑定窗口管理器的镜像：

```sh
VEYRA_DISK=build/objects.raw \
VEYRA_INIT_SLOT=0 \
VEYRA_INIT_GRAPHICS=1 \
VEYRA_INIT_NAMED_GRANTS=viewer,editor \
./build.sh
VEYRA_DISK=build/objects.raw VEYRA_DEVICES=1 ./run.sh
```

配置只授权首次启动并经过安装 ID 校验的 Process；手工重启或被它启动的子应用不会继承显示租约或执行权限。根终端可按实际进程 OID 执行 `gui <OID>`（0撤销）、`execgrant <OID> <应用名称>`、`execrevoke <OID> <应用名称>`、`pause/resume/kill <OID>`。对应用授予执行权不授予代码读取权。

## 验收标准

- 真实 ARM64 EL1/EL0 地址空间隔离、动态内存、抢占调度和退出回收。
- 磁盘中持久化的具名应用在启动后可通过对象身份安全启动，多实例互不干扰。
- 普通EL0窗口管理器在指定启动实例中获得图形/输入租约，创建自己的 Surface；其他客户端主动共享画布，未授权内容不可见。
- 窗口管理器能合成多个客户端的真实像素，提交 VirtIO-GPU，并对指定客户端路由键鼠输入。撤销共享/执行能力立即阻止后续对应操作。
- 普通EL0程序拥有独立 Terminal 对象，支持原生脚本求值、UTF-8输出、对象权限与错误回滚。
- 进程终止后，Surface、Terminal、权限和全部非内核物理页恢复；不以模拟输出或固定容量数字替代实测。

`tests/desktop_ready.py` 是上述完整链路的验收探针：先持久化客户端目录，冷重启自动授权并运行普通EL0管理器，实际运行两个独立同名客户端，检查图形、解释器、权限、像素、进程控制和回收。正常CI模式还使用 QMP 注入真实 VirtIO 输入并抓取 GPU 输出；本地受限环境可用 `VEYRA_BOOT_SERIAL_ONLY=1` 跳过宿主QMP，仍进行实际EL0绘制及内核输入路由验证。

## 仍然不是完整桌面或成熟操作系统

目前图形模式为 320×200 的实验性 VirtIO 扫描输出，每进程一个离屏 Surface；还要实现窗口布局、窗口装饰、文本字体、控件、焦点选择、剪贴板、更高分辨率/像素格式和本机硬件驱动。原生终端是有界 Virel AST 解释器，不是完整自举编译器。桌面可先用宿主 Virel 编译器生成EL0镜像；完整 Virel 自举、USB/蓝牙/音频、真实机器兼容性、完整通用 Data 迁移、全内核 EL1 并发及极限 OOM 等不应被声称已经完成。
