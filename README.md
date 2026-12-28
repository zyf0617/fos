# LAB-3：中断与异常初步

## 实现状态

本分支在 Lab 2 内存基础上完成 Lab 3：

- 安装 S-mode 内核 trap 入口，保存并恢复完整通用寄存器上下文；
- 通过 PLIC 识别 UART 外部中断，支持字符、换行和 Backspace 回显；
- 通过 SBI TIME 扩展为每个 hart 设置定时事件；
- 由 CPU-0 在自旋锁保护下维护全局 ticks；
- 保留 Lab 2 的物理内存和 Sv39 回归自检。

构建与运行：

```bash
source ../env.sh
make clean
make build
make run
```

可重复执行的启动与内存回归测试：

```bash
source ../env.sh
make test
```

`make test` 会执行两次有界 QEMU 测试：第一次检查双 hart启动、Lab 2 内存自检和
Lab 3 真实时钟中断；第二次向串口注入字符、Delete/Backspace 和回车，验证
PLIC/UART 外部中断链路。两次测试均会确认未发生 panic，日志保存于
`target/lab3-test.log` 和 `target/lab3-uart-test.log`。

启动后的关键输出应包含：

```text
cpu 0 is booting with OpenSBI!
lab-2 memory self-test passed
cpu 1 is booting with OpenSBI!
ticks = 1
ticks = 2
ticks = 3
lab-3 timer interrupt test passed
```

内存自检位于 `src/kernel/mem/test.c`；中断入口和分发位于
`src/kernel/trap/trap.S` 与 `src/kernel/trap/trap_kernel.c`。运行 `make run`后也可手工输入字符，
观察 UART 回显、换行和 Backspace。
