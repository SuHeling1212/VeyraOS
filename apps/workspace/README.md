# Veyra Object Workspace

独立的 Virel 原生 EL0 对象浏览器。使用完整的 VeyraOS ARM64 `virt` 内核和 1920×1080 Surface。对象树与元信息通过受权限检查的 SDK 查询，不读取宿主文件系统、不访问设备 MMIO，不修改对象或获取内核特权。

在仓库根目录构建（JDK 21、AArch64 工具链、QEMU ARM64、对应版本 Virel）：

```sh
./apps/workspace/build.sh
# 使用新磁盘文件，不要覆盖已有对象盘。
export VEYRA_DISK="$(mktemp)"
python3 tools/deploy.py "$VEYRA_DISK" install workspace build/workspace.bin
python3 tools/deploy.py "$VEYRA_DISK" boot workspace --graphics --inspect
./build.sh
VEYRA_CPUS=4 VEYRA_DEVICES=1 VEYRA_DISPLAY=gtk ./run.sh
```

方向键选择、Enter 进入、Backspace 返回父对象、F5 刷新、Esc 关闭。鼠标移动、滚轮选择、重复点击进入。只显示被授予读取权限的对象。

`python3 tests/workspace.py` 在独立临时对象盘上执行真实命名安装、生产内核启动、1080p 扫描输出、选择与进入设备、返回时逐像素比较及应用退出。截图保存在 `build/workspace-*.ppm`。

本程序不属于内核，不是默认启动程序；开机运行须由磁盘中的显式启动策略指定。当前支持的是 QEMU virt/VirtIO 2D 的 CPU 光栅化，并非 Raspberry Pi 物理显示或原生 V3D/Vulkan。树莓派早期内核尚没有完整用户态应用及图形服务；第三方 Pi 5 模型也没有显示控制器。
