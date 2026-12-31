# VeyraOS ARM64

Virel 编写的 ARM64 实验内核。目标为 QEMU virt、GICv3、Cortex-A57、320 MiB、PL011。冷启动时在 EL1 执行内核自检，调度两个隔离的 EL0 任务，随后进入串口控制台与磁盘任务调度循环。有独立的实验对象盘，没有登录界面、命令解释器或图形。

## 启动

在包含 build/veyra.elf 的发布目录执行 ./run.sh。需要 qemu-system-aarch64。结束时从宿主终止 QEMU。无交互检查使用 python3 tests/boot.py，会核对每条串口输出，回送中文、NUL 和 0xff，随后结束虚拟机。

从源码构建需要 JDK 21、gcc-aarch64-linux-gnu 和 Virel 3380a22503408805d949b65500c80fc157732e57。默认相邻目录 ../repo 为编译器源码，亦可指定 VIRELC。复测命令如下。

```sh
for level in 0 1 2 3; do
    OPT=$level ./build.sh || exit 1
    python3 tests/boot.py || exit 1
done
```

## 内核和运行库的分工

Virel 裸机后端建立启动入口、异常向量、页表、GIC 和 EL0 保存区。kernel/main.vir 是受信任的启动与验收入口，kernel/ 下各模块负责资源策略。EL0 仅提交数值和字节，调用身份由正在调度的 Process 绑定，不接受用户提供的身份或地址。

| 阶段 | 可验证行为 |
|---|---|
| K0 | 独立构建、启动脚本、GitHub Actions 配置 |
| K1 | 验证 EL1 启动和 CPU 编号 |
| K2 | 分配 4 KiB 页，撤销映射，验证 EL0 数据异常和失效任务句柄 |
| K3 | 注册、嵌套、按身份查找、非级联注销 |
| K4 | 每个受管目标对应 Policy，1 读、2 写、3 所有者，0 移除授权。验证同名隔离、降权、撤销和转让 |
| K5 | 真实虚拟定时器中断计数递增 |
| K6 | 单核轮转、抢占握手、让出、退出、回收上下文 |
| K7 | 双方获准映射同一页，屏障发布消息，SVC #3 上报结果。另测撤销后访问故障 |
| K8 | 驱动注册、PL011 重新发现、收发。两个任务输出 EL0，只有一个获准，串口只出现一次 |

## 限制

- 十个动态槽，启动时两个自检任务使用内置模板。可另外装载独立 EL0 镜像，每批在一到四个 CPU 上各运行一个就绪任务。
- EL1 模块共同受信任，必须由内核为每个目标维护唯一策略。Registry.retire 属于内部原语。注销后由系统根接管其资源，磁盘任务的主体与运行时编号仅驻留内存。
- Channel 为合作任务提供单页双向读写，固定在虚拟槽 1，每主体最多绑定一个上下文。撤销映射不抹去已读数据。磁盘任务另有独立的字节队列。CPU.request 提交单个 u64 事件，示例分别保留首个和最新值。
- 驱动表目前只挂载 PL011。内核诊断走受信任 io，EL0 通过调度器转发。空闲时通过串口中断或最长 10 ms 定时器唤醒，任务运行期间轮询输入，尚未实现设备树枚举、USB、HDMI 及树莓派移植。
- tests/boot.py 验收模拟器行为，不代表真机性能。CI 需要能够检出指定的 Virel 提交。

## K9 统一对象空间

EL1 创建唯一的 Registry。根对象 OID 为 1，启动时第二个对象为串口输出端点。每个登记资源对应一个 Entry，关联目标与唯一的 Policy。对象名称允许重复。按 OID 映射到紧凑数组，反向查询按引用扫描。删除时用尾项填补空槽，单次启动内不复用编号。重启后不能使用旧编号恢复对象。

测试客户端用 CPU.request(2 ** 63 + oid) 在当前进程选择目标，低半区沿用 K7 数值上报。内核按实际调度的主体检查权限。进程只保存编号，输出时重新解析并核对设备策略，不能用另一个可写对象替代串口。readable 和 writableTarget 只记录选择时的测试结果，不作为权限凭据。客户端并未获得 EL1 引用。

范围限于内核注册的 Resource。普通 Virel 实例不会自动提升。K9 的 OID 不跨重启。磁盘任务的 Job 在启动时登记，退出时统一注销。tests/registry.vir 循环检查 1024 个对象的注销、失效编号和位置更新。

## K10 到 K15

- K10 的 Directory 由受信内核从系统根按点分路径逐层查找，逐项检查读权限。支持给同一资源绑定多个名称，移除别名不销毁目标。
- K11 释放执行上下文时清除选择的对象编号。主体可以比任务活得更久。注销主体时清除其授权，仍存活的资源由系统根接管。
- K12 动态任务选择 OID 后可调用 CPU.invoke(1) 查询计数、CPU.invoke(2) 增加计数。内核按读写权限分派，成功返回计数加一，拒绝返回零。仅提供这两个方法，未开放任意方法调用。
- K13 的 drivers/block.c 是特权 ARM64 原生驱动，使用 QEMU VirtIO MMIO 现代协议、单请求队列和 FLUSH。旧记录区使用专用镜像前 8192 字节。默认镜像在 build/objects.raw。可设置 VEYRA_DISK 指向专用测试镜像，请勿传入真实磁盘。
- K14 的 Store.publish 把公开标量字段写入快照。路径在存储对象内唯一，重复创建会抛出异常。字段类型限 number、boolean、string。私有字段不保存，遇到不支持的公开字段拒绝提交。
- K15 每次提交重写备用快照，按代数和 CRC32 选择最新有效版本。单份快照共 4096 字节，含 16 字节头。两份均损坏且磁盘不全为空时进入恢复控制台。collect 从未取消根标记的路径追踪显式 link 关系，压缩仍可达记录。上一代副本可能仍有旧内容。

```text
Workspace=new Store()
if not Workspace.has("Docs.Note") {
    note=new Note("维瑞尔") at Workspace.Docs.Note
    note.title="第二版"
    Workspace.save("Docs.Note",note)
}
restored=Workspace.load("Docs.Note",new Note(""))
```

旧版 Store 中 at 只在创建时提交一次，后续修改调用 save。load 填充同类型实例，不恢复旧引用身份。unroot(path) 取消根标记，之后调用 collect() 回收不可达记录。普通 destroy 不会自动删除磁盘记录。Store 仅支持受信任 EL1 的单写者，存储路径与运行时 Directory 分开，尚未持久化授权、任意嵌套对象或进程。

运行 ./build.sh 后执行 python3 tests/recovery.py，会使用独立临时盘反复冷启动，验证数据校验、回退、拒绝无效磁盘、显式更新和循环回收。测试期间会临时构建包含 tests/gc.vir 的镜像，结束后重建常规镜像。

## 单独编译与加载应用

```sh
./build.sh
echo 'io.println("Hello Veyra")' >build/hello.vir
../repo/virelc --target arm64-el0 build/hello.vir -o build/hello.bin
python3 tools/install.py build/objects.raw 0 build/hello.bin
./run.sh
```

在串口启动完毕后依次按 Ctrl+] 和数字 0 运行。仅在关机时安装。槽号 0..9，每槽最多 2 MiB，分区从偏移 512 KiB 开始。应用采用 Virel 平坦 EL0 格式，CRC32 仅检测损坏。应用只能经受控出口打印，调度器轮转运行磁盘任务，发生异常时回收出错任务。原有两任务自检仍内置。

arch/arm64/virt.h 负责板级设备映射、代码装载映射、动态上下文创建释放和共享页分配、映射、撤销。早期启动与 EL1 自身异常入口仍依赖 Virel virt ABI。仅限 320 MiB 配置。tests/load.py 在内核镜像不变时验证了两种程序、空槽、损坏和故障后的再次运行。

## 持久化对象图

新建镜像默认 512 KiB。前 8 KiB 保留给 K15 Store，偏移 256 KiB 和 384 KiB 各有一份 128 KiB 图快照。小于 512 KiB 的旧镜像只启用旧记录功能。升级前先备份，关机后可用 Python 对恰好 8192 字节的原版专用镜像追加 516096 个零字节。不要让其他数据占用这些区域。

内核中 Persistent 为挂在 Directory 上的 Graph，以下代码在初始化完成后使用。

```text
doc=new Document("memo") at Persistent.Memo
doc.title="一份文档"
doc.revision=2 ** 91 / 3
shared=new Resource("shared")
doc.link(shared)
doc.link(shared)
shared.link(doc)
Persistent.sync()
assert(tree.lookup(root,"Persistent.Memo")==doc)
```

- publish 立即提交，重名拒绝。应用终止时由内核自动 sync，已打开计数对象的程序也可用 CPU.invoke(4) 主动同步整张图，返回 1 表示成功。修改和下一次同步之间断电仍会丢失更新。普通 EL1 代码可提前 sync。
- Graph 保留独立的跨启动 identity()，运行时 OID 仍只在本次启动有效。先恢复所有实例，再连接引用、授权和所有者。稳定身份、公开标量、Resource 内部状态、link 关系和 Policy 写入同一代快照。
- Persistent.unlink 取消名称。同步从剩余根追踪子对象、所有者和授权主体，未到达的对象不写入新一代。旧副本可能仍含这些对象，内存注册表另行管理。
- 不改变数据时不重写快照。更新时先写备用区数据并刷新，再写含代号、校验值和长度的首块并刷新。这里采用整图快照，未实现增量日志。
- 支持 Resource 和在 kernel/schema.vir 显式登记的派生类（现有 Document）。通过 link 表达共享或循环关系。未自动序列化任意私有字段、集合字段、函数或执行上下文。支持多段挂载名，旧 Store 记录未自动转换成 Graph。
- 控制台加载的程序调用 CPU.invoke(1) 读、CPU.invoke(2) 加一，成功返回值加一，失败返回零。计数对象按安装实例分配，退出撤销临时主体。重新安装会产生新标识，旧数据仍保留。该标识只用于区分受信任的离线安装，不用于验证镜像来源。
- python3 tests/graph.py 验证多块图、循环、别名、类型、权限、自动写回、损坏回退和重装隔离。在专用测试镜像操作，不会修改默认对象盘。

## ARM64 动态地址空间

QEMU virt 需要 320 MiB。高端 192 MiB 由内核接管。前 2 MiB 用于页表、上下文和分配元数据，166 MiB 用作 2 MiB 块池，末尾 24 MiB 提供 6144 个共享页。每个任务按需领取八个独立块，仍有固定的 16 MiB 预算。创建时清零，释放时解绑映射。当前上下文表可同时容纳十个任务。

arch/arm64/enter.S 管理 EL0 进入、返回、时钟抢占、SVC、异常和寄存器保存。自检程序独立编译后复制进用户代码区。内核不再传 --task-a。EL1 初始引导、基础页表、定时器初始化仍来自 Virel。保存通用寄存器、全部 32 个 128 位向量寄存器、FPCR、FPSR 和 TPIDR_EL0。tests/context.py 用两个独立 EL0 汇编程序实例交替验证上下文，并重复回收。

使用 VEYRA_TEST_ARENA=1 ./build.sh 和 python3 tests/boot.py 验证十个地址空间、上下文耗尽、同一虚拟页的独立映射、撤销故障及句柄过期。

## 磁盘任务控制台

每条命令先按 Ctrl+]，再输入下表中的字符。N 和 M 各代表一位槽号。每槽最多运行一个实例。串口控制台持有管理权限，应用的输出不会被解释为命令。

| 输入 | 操作 |
|---|---|
| N | 启动 |
| sN / pN / rN / kN | 查询、暂停、恢复、终止 |
| hN / lN | CPU 时间片选用 125000 或 62500 个计时器刻度，系统调用会提前交还 CPU |
| iN 后跟一个原始字节 | 向 N 投递输入，队列上限 32 字节 |
| cNM / dN | 授予 N 向当前 M 实例发送的权限，或取消 N 的发送权限。重启 M 不继承旧连接 |

CPU.invoke(3) 阻塞接收，CPU.invoke(256+b) 发送一个字节并返回成功 1 或失败 0。CPU.invoke(1000+ms) 睡眠 0 到 60000 毫秒，按虚拟计时器唤醒。每个实例单线程，暂停保留队列。输出以字节交错，阻塞磁盘操作仍会引入调度延迟。python3 tests/multi.py 覆盖十槽运行、无限循环抢占、异常退出、消息、失效连接和重复回收。

## 存储故障

VEYRA_DISKLESS=1 ./run.sh 可无盘启动。磁盘不可用、两份快照校验均失败或读取的字段超出校验范围时，串口报告原因并进入 recovery console。保留回显，禁止装载磁盘程序，不自动格式化。请关机后备份并修复镜像。python3 tests/rescue.py 逐字节比较故障前后的磁盘。CRC 只用于发现意外损坏，磁盘内容仍须可信。

## 任务动态页

每个磁盘程序可独立申请 256 个额外的 4 KiB 页。n 为 1 到 256，页内索引 i 为 0 到 511。CPU.invoke(62000+n) 申请清零页，CPU.invoke(63000+n) 释放本任务拥有的页，CPU.invoke(64000+n) 将本任务的页映射到已授权接收方同一页号。成功返回 1，失败返回 0。用 Shared.load(n*512+i) 和 Shared.store(n*512+i,value) 访问。普通对象的内存仍由运行时管理。

Ctrl+] 后输入 mNM 允许实例 N 与 M 共享读写页。输入 uN 撤销这条关系和对应映射。此权限独立于字节队列。接收方已有映射时拒绝覆盖，不能二次转授收到的页。释放、终止或替换授权关系时撤销关联映射。撤销后再访问会终止出错的任务，已经复制的内容无法收回。

例如 new Document("memo") at Persistent.Work.Notes.First 会按需创建前缀节点。前缀由内核管理，重启后按叶子名称重建，不保留前缀节点的临时权限或身份。叶子可有多个别名，不允许同名叶子兼作前缀。unlink 删除指定名称和已经空出的前缀，retire 后同步会清理已销毁对象的全部名称。这里的目录结构只定义名称，不能代替对象之间的授权。

tests/powercut.py 在同一磁盘上反复启动两个应用，收到同步成功后在它们退出前强制停止 QEMU，再核对两者不同的计数。它验证的是虚拟机进程被停止后的恢复，不覆盖真实硬盘丢失缓存或写入过程中物理断电。

## 辅助核

默认单核。可用 VEYRA_CPUS=4 ./run.sh 在 QEMU virt 启动四核。CPU0 通过 PSCI 启动最多三个辅助核。每核有独立工作描述符，CPU0 独占分配决策，按 2 MiB 块分配清零工作，等待所有写入完成后才发布地址空间。辅助核空闲时进入 WFE。各核有独立的页表根、内核栈和时钟中断。磁盘任务可以跨核迁移。主核统一分派并等待本批所有任务交还执行权，然后串行处理事件和撤销映射。尚未支持 CPU 热插拔、各核独立运行队列和异步磁盘请求。没有验证真机缓存一致性或性能增益。

VEYRA_TEST_SMP=1 ./build.sh 后执行 VEYRA_CPUS=4 python3 tests/boot.py 会额外创建和释放 20 次地址空间，并检查每个辅助核都完成过清零工作。三个 EL0 任务随后轮换 CPU 进行 12 轮抢占，撤销映射后再由主核验证异常。
