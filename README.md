# VeyraOS ARM64

Virel 编写的实验内核。默认构建仅启动 EL1 内核及调度器，不运行自检任务或用户应用。串口提供诊断以及明确授权的前台字节流。旧的特权交互命令已移除。

- [当前架构、SDK、驱动和验收记录](docs/native.zh-CN.md)
- [历史版本的命令和开发笔记](docs/history.md) 仅供旧盘迁移和测试移植参考。
- [内核结构、权限与验收边界](docs/kernel.zh-CN.md)
- [VKM 3 模块 ABI 与测试](docs/vkm.zh-CN.md)

## 运行对象浏览器

使用 JDK 21、aarch64-linux-gnu-gcc 和带 VirtIO 显示模块的 QEMU。相邻目录 repo 内使用 Virel c04be9f 或显式设置 VIRELC。只在新建的测试盘上运行以下示例。

```sh
./examples/inspector/build.sh
export VEYRA_DISK="$(mktemp)"
python3 tools/install.py "$VEYRA_DISK" 0 build/inspector.bin
VEYRA_INIT_SLOT=0 VEYRA_INIT_GRAPHICS=1 VEYRA_INIT_INSPECTOR=1 ./build.sh
VEYRA_DEVICES=1 VEYRA_DISPLAY=gtk ./run.sh
```

方向键或滚轮选择，Enter 进入，Backspace 返回，F5 刷新，Esc 退出。点击选中，再次点击进入。无桌面环境可用 `python3 tests/inspector.py` 运行 QMP 验收。

![QEMU 真实帧，根对象及滚动后选中的类集合](docs/inspector.png)

显示使用 CPU 和 VirtIO-GPU 2D。可通过 Vulkan Venus SDK 在已授权的用户态应用执行离屏渲染；当前验证使用宿主 Mesa Lavapipe 软件 Vulkan，尚未验证物理 GPU 加速与窗口交换链。

## Raspberry Pi 实验平台

独立的 Pi 4 ARM64 早期启动与 Pi 4/5 V3D 固件资源发现，见 [树莓派移植状态](docs/raspi-gpu.zh-CN.md)。不代表完整真机内核或原生 Vulkan 已完成。
