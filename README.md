# LAB-4：第一个用户进程与用户态陷阱

## 当前实现

基于个人 `lab-3` 分支接入课程 `lab4` 模板（来源提交 `11fd5f65bfc9fbc826a6388849aba9cbb3ed016a`）。保留原有 OpenSBI 任意 boot hart 初始化、内存自检及内核态中断处理。

- 首进程 `proczero` 拥有独立 Sv39 页表、用户代码页、用户栈、内核栈与 trapframe。
- 用户代码从 `0x1000` 运行，零页不映射；代码 RXU、栈 RWU，trampoline/trapframe 不允许用户直接访问。
- 经 `swtch → trap_user_return → user_return → sret` 首次进入 U-mode。
- 用户 `ecall` 进入 `user_vector → trap_user_handler`；`SYS_helloworld` 输出并返回 0，未知调用号返回 -1，保存的 PC 前进 4 字节。
- 用户态时钟和 UART 中断保存及恢复通用寄存器、PC 和栈。UART 路由到运行首进程的 hart0。
- 用户异常停止故障执行，切回原内核上下文并回收该进程资源；内核继续响应中断。
- 物理页耗尽返回 NULL；映射失败回滚新建叶项和中间页，首进程构造完成后才发布。

本阶段只有一个用户进程；尚未实现多进程调度、fork/wait/exit 和文件系统。内核栈在启动时预分配，故障进程回收不释放该启动资源。本内核当前只保存整数寄存器，不提供用户浮点上下文切换。

## Spec Coding 工作流

1. 阅读 `spec/design.yaml` 与 `spec/patches/lab4.yaml`。
2. 补全 `spec/modules/process.yaml`、`spec/modules/usertrap.yaml` 中四个函数的 pre/effects/post。
3. 单独提交规格，再按规格实现并运行验收，最后提交代码。

课程首次提供的 boot 规格假定 hart0 为 boot hart。本项目保留已验证的任意 boot hart 支持，并同步调整相关规格。Lab1–3 的继承规格也按个人实现校正，例如 printf 格式、UART 初始化与 timer 初始化顺序。

可重点阅读：`src/kernel/proc/proc.c`、`src/kernel/trap/trap_user.c`、`src/kernel/trap/trampoline.S` 和 `src/kernel/proc/swtch.S`。C 结构体通过静态断言检查关键汇编偏移。

## 构建与运行

需要 RISC-V GCC/binutils、QEMU、make、xxd 和 Python 3。构建会自动选择可用的交叉编译器。macOS 已有原生工具时可直接执行；Ubuntu 使用解包工具链时，先 `source ../env.sh`。

编译显式指定 RV64GC、Zicsr、Zifencei 和 lp64d ABI，避免不同 GCC 默认配置导致 CSR 或 `fence.i` 汇编失败。依赖文件只记录项目头文件；切换宿主系统、工具链安装位置，或首次使用本修订时，先清理旧产物（包括 `make clean TARGET=target/tests`），避免旧依赖引用另一台机器的路径。

若解包版 QEMU 找不到默认 OpenSBI 固件，可先指定项目自带固件；`make run` 和两种验收均支持此环境变量：

```bash
export OPENSBI="$OSLAB_ROOT/toolchain/usr/lib/riscv64-linux-gnu/opensbi/generic/fw_dynamic.bin"
```

```bash
make clean
make build
make run
```

QEMU 默认使用 `virt`、双 hart、130 MiB 内存和默认 OpenSBI；可用 `make run CPUNUM=1` 运行单 hart，内核常量由同一选项同步。保留 `OPENSBI=路径` 参数供需要固定固件的环境使用。

预期关键输出：

```text
cpu 0 is booting with OpenSBI!
cpu 1 is booting with OpenSBI!
lab-2 memory self-test passed
lab-4 entering user mode
proczero: hello world!
proczero: hello world!
ticks = 1
ticks = 2
ticks = 3
lab-3 timer interrupt test passed
```

两条 CPU 提示可能交换顺序。输入普通字符、退格和回车可观察串口回显；QEMU 用 Ctrl-a 后按 x 退出。

## 可重复验收

```bash
make test
make test-lab3
```

完整验收还包含三种内核紧急报错场景：普通调用、持有打印锁、CPU 中断嵌套计数损坏。它们必须输出一次原始错误信息并停止当前 hart；`python3 tests/test_lab4.py --panic` 可单独运行。紧急输出绕过正常锁和计数，由首个 panic 调用者输出；仍依赖 UART 硬件可用，不保证全机其他 hart 已同步停止。

`make test` 先检查增量构建，再构建八种隔离镜像并运行真实 QEMU：

所有镜像启动时还检查 `memmove` 的双向重叠复制、原地复制、零长度和独立缓冲区复制，确保内存搬移符合基础库契约。

| 场景 | 验证内容 |
|---|---|
| 默认入口 | 两次 hello world、双 hart、内存自检、持续计时及 UART 编辑回显 |
| 用户现场 | 两次返回值为 0；未知调用返回 -1；带整数寄存器哨兵的用户执行跨越时钟和 UART 中断后仍可继续 |
| 未知调用 | 显式未知号返回 -1；后续用户执行和中断正常 |
| 零页访问 | load page fault（cause=13、stval=0）；停止用户执行并完整回收资源；之后内核 ticks 继续推进 |
| 代码页写入 | store page fault（cause=15、stval=0x1000）；代码不可写 |
| trapframe 读取 | load page fault；无 PTE_U 的共享陷阱页不可被用户读取 |
| 内核地址跳转 | instruction page fault；用户页表不暴露内核入口 |
| 单 hart | CPUNUM=1 下首进程、时钟及串口正常 |

六个测试镜像还验证内核物理页池耗尽、页表映射和 walker 的分配失败回滚，以及首进程各分配阶段的失败回收。回收前后核对内核和用户空闲页计数，并验证旧映射不受影响、半初始化进程没有发布。内核只读段权限和内核栈保护页也由页表断言检查。页表映射提交和回滚只检查本次修改范围，并验证其他子树保持不变。测试宏 `LAB4_TEST` 下的专用调用号 98/99 仅用于报告寄存器检查和读取 tick；默认镜像不包含它们。

增量构建检查包括无修改时产物不重建、TESTING 开关生效且默认镜像无测试代码、链接选项变化触发重建；验收不再依赖每次强制重编译。

`make test-lab3` 禁用用户进程入口，保留对内核态启动、内存、时钟及串口的验收。测试构建和串口日志保存于 `target/tests/<场景>/`；有限等待后主动终止 QEMU，内核主循环本身不退出。

测试没有操作开发板；当前实现及验收面向 QEMU。课程参考代码、个人实现和测试均保留在同一仓库历史中。
