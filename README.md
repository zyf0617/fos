# Lab 6：多进程调度与生命周期

本分支承接 `lab5`，实现 [Gitee C 版 Lab 6](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/lab6) 提交 `7effc117` 的课程要求。默认`LAB6=1`：32个进程槽、QEMU 1/2 hart调度、用户/内核时钟抢占、fork/exit/wait、通道睡眠唤醒、定时睡眠及睡眠锁。每槽独立内核栈带guard页；继续使用已有安全用户复制、页表复制及分配失败回滚。

```sh
make build                      # 默认QEMU双核，Lab6课程ABI
make run                        # fork → sleep(30) → exit(1234) → wait演示
make run CPUNUM=1               # 单核同一调度与生命周期
make test-lab6                   # 1/2核课程与边界验收；等同make test
make build PLATFORM=vf2         # 保留开发板镜像构建；实板尚未运行验收
```

首进程PID为1，正常运行时持续收养、wait孤儿。普通进程退出或用户故障后保留ZOMBIE及资源，wait成功复制**32位int**退出码后回收；坏指针不消费僵尸。首进程死亡保留ZOMBIE到重启，其他进程继续运行。只保存整数现场，用户浮点/向量关闭；不包含exec、文件系统或公平性保证。

| 编号 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 服务 | brk | mmap | munmap | print_str | print_int | getpid | fork | wait | exit | sleep |

`print_str`按原文输出，最长127字节加NUL；`print_int`按有符号32位输出；sleep长度是共享tick数，每tick名义约100ms。调用0及未注册编号返回-1。

默认课程运行层在`src/kernel/proc/scheduler.c`；独占资源仍由`proc.c`管理，调度锁及状态放在固定槽中，资源回滚不会破坏锁。锁序、阶段规格冲突及实现顺序见[Lab6实施契约](docs/LAB6_PLAN.md)，测试与限制见[Lab6验收记录](docs/LAB6_VALIDATION.md)。

生产镜像不包含测试故障注入或200号内部探针；配置变化触发重建，测试产物分目录保存。

## 当前目录与入口

- `src/kernel/`：内核；`main.c`负责初始化，`proc/scheduler.c`是Lab6调度与生命周期入口。
- `src/user/initcode.c`：默认首个用户程序。
- `tests/`：用户态测试程序与宿主Python验收脚本。
- `spec/`：模块契约；`docs/`：实施说明与验收证据；`target/`：构建镜像及运行日志。

`make test`默认运行Lab6，旧实验使用各自的`test-lab3/4/5`入口。Lab 6 验收摘要记录源码及构建文件、测试程序的指纹；缺少必要文件或验收期间源码改变会报错，不能沿用该次成功结论。课程复核结果见[Lab 6 验收记录](docs/LAB6_VALIDATION.md)。


前序实验可运行 `make test-lab3`、`make test-lab4` 和 `make test-lab5`。使用 `make run LAB6=0` 启动 Lab 5 演示。
