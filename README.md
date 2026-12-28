# fos — RISC-V 64 教学操作系统内核

ECNU 操作系统实验课（RISC-V 64）实现仓库，按实验分阶段维护独立分支：

| 分支 | 实验内容 |
| --- | --- |
| `master` | Lab 0：开发环境配置与仓库总览 |
| `lab-1` | Lab 1：机器启动、双核引导与串口输出 |
| `lab-2` | Lab 2：物理内存管理与 Sv39 三级页表 |
| `lab-3` | Lab 3：中断、异常、时钟与 PLIC/UART |
| `lab-4` | Lab 4：第一个用户进程与用户态陷阱 |
| `lab5` | Lab 5：用户虚拟内存与系统调用 |
| `lab6` | Lab 6：多进程调度与生命周期 |
| `lab7` | Lab 7：磁盘驱动、LRU 缓冲缓存与位图管理 |
| `lab8` | Lab 8：索引节点、目录项与路径解析 |
| `lab9` | Lab 9：文件管理、设备文件、`exec` 与全系统整合 |

## 基本用法

切换到对应实验分支后执行：

```sh
make build        # 构建内核（Lab 7–9 同时构建 disk.img）
make run          # 在 QEMU RISC-V virt 中运行
make test         # 运行当前分支对应的自动化验收测试
```

环境需要 RISC-V 64 GCC/binutils、`make`、`xxd`、`python3` 与 `qemu-system-riscv64`。退出 QEMU：先按 `Ctrl-a`，再按 `x`。
