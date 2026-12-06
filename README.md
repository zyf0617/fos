# Lab 6：多进程调度与生命周期

本分支承接 `lab5`，实现多进程调度、用户/内核时钟抢占、`fork`/`exit`/`wait` 生命周期管理、通道睡眠唤醒、定时睡眠与睡眠锁。

## 主要实现

- **进程表与多核调度（`src/kernel/proc/scheduler.c`）**：32 个进程槽，每槽带独立内核栈与 guard 页；支持 QEMU 1/2 hart 调度与安全跨核迁移。
- **进程生命周期**：`fork` 完整复制代码/堆/栈/`mmap` 与 `trapframe`（分配失败全量回滚）；`exit` 与用户故障保留 `ZOMBIE`，`wait` 复制 32 位 `int` 退出码后回收（坏指针不消费僵尸）；首进程（PID 1）持续收养孤儿。
- **同步与睡眠**：通道 `sleep`/`wakeup`、`timer_wait`（共享 tick 约 100ms）、睡眠锁 `sleeplock`。
- **抢占与现场**：用户态与无自旋锁的内核态时钟中断均可抢占；仅保存整数现场，用户浮点/向量关闭。

## 系统调用表（1–10）

| 编号 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 服务 | `brk` | `mmap` | `munmap` | `print_str` | `print_int` | `getpid` | `fork` | `wait` | `exit` | `sleep` |

## 常用命令

```sh
make build                      # 默认 QEMU 双核构建
make run                        # fork → sleep(30) → exit(1234) → wait 演示
make run CPUNUM=1               # 单核模式运行
make test-lab6                  # 1/2 核自动化验收（等同 make test）
make build PLATFORM=vf2         # VisionFive2 镜像构建（实板待验）
```

历史实验可通过 `make test-lab3`、`make test-lab4`、`make test-lab5` 回归验证；使用 `make run LAB6=0` 启动 Lab 5 演示。
