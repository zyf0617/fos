# Lab 1 机器启动

`make run` 用 QEMU RISC-V virt 启动两个 hart。需要 RISC-V GCC 和 binutils，可用 `TOOLPREFIX` 指定工具链前缀。退出 QEMU 时先按 `Ctrl-a`，再按 `x`。

两个 hart 分别从 `_entry` 取得独立的栈，并把 hart ID 放进 `tp`。`start` 在 M-mode 建立返回现场，再通过 `mret` 进入 S-mode 的 `main`。每个 hart 都会输出自己的启动行和一行格式化测试。两核输出的先后顺序由调度决定，`printf` 用同一把 UART 自旋锁保护整次输出。

启动时应看到 `cpu 0 is booting!` 和 `cpu 1 is booting!` 各一次。两行格式化测试应完整显示字符 `A`、十进制 `-42`、十六进制 `2a`、指针、字符串 `ok` 和字面量 `%`。
