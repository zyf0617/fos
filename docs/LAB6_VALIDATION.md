# Lab 6 验收记录

## 2026-12-06 课程复核

Gitee 的 C 版 [Lab 1–6](https://gitee.com/christinaaa/ecnu-oslab-2026-task/branches) 线上提交与对应的本地 `course/lab1` 至 `course/lab6` 快照一致。使用 macOS、`riscv64-elf-gcc` 16.2.0 和 QEMU 10.2.2 从独立目录复验各阶段。

| 实验 | 验收入口 | 结果 |
| --- | --- | --- |
| 1 | `make run` | 两个 hart 分别输出启动信息，两行格式化结果完整 |
| 2 | `make test OPENSBI=default` | 物理页管理、Sv39 内核页表、映射与解映射通过 |
| 3 | `make test OPENSBI=default` | 内核陷阱、时钟及串口中断通过 |
| 4 | `make test` | 首个用户进程、上下文保持、用户陷阱及权限隔离通过 |
| 5 | `make test-lab5` | QEMU 用户复制、堆、栈、mmap 及页表复制/销毁通过。VF2 镜像构建与静态检查通过，课程要求的实板运行仍待验收 |
| 6 | `make test-lab6` | QEMU 单核和双核的 9 个场景、生产镜像、配置切换及 VF2 镜像构建通过 |

Lab 6 同时重跑了历史配置的 `make test-lab3`、`make test-lab4`、`make test-lab5`，均通过。Lab 5 的 Linux 宿主 MMIO 探针在 macOS 上按测试脚本跳过。


## 2026-11-03：对照本次课件复核

- 已读取课程目录中的 `实验课/实验课件/lab-6.pptx`（共8页），并重新获取助教仓库 `course/lab6`；远程提交仍为 `7effc11729eaeb2231d49f0cdcf41619da5e9ca4`。
- 课件要求的上下文切换、创建与调度分离、fork/wait/exit/sleep、时钟抢占，以及指导书要求的睡眠锁，均有现有实现；本轮无需新增内核功能。
- 实际重新执行 `make test-lab6`，结果 PASS：九种场景分别在QEMU单核、双核运行成功；生产演示、配置切换与旧Lab5演示也通过。
- 课程前四例分别验证PID1打印、两次fork的1/2/4次输出、堆/栈/mmap独立复制及32位退出码1234、sleep至少30个共享tick及父进程回收。
- VF2镜像构建通过；未连接开发板，不代表实板运行通过。
- 23份YAML规格均可解析，165项函数契约未发现空条目；`git diff --check`通过。契约完整性检查不等于形式化证明，运行行为以本轮测试为依据。
- 本轮摘要的源码指纹为 `6628552e724c9ca278a90e0c02d7df199fa9cf5310b9b64ee30ab0be53b572d7`，见 [summary.json](../target/tests/lab6/summary.json)。本轮更新说明文档；既有本地修改仍未提交或推送。
- 课件第8页提到内核态时钟中断尚有待修复；助教现行规格要求安全的内核态抢占。当前实现已保存/恢复内核trap现场，场景7实际覆盖内核循环被抢占后的继续执行。

以下保留历史验收记录。


日期：2026-10-29。分支：`lab6`；课程来源：助教`course/lab6`提交`7effc11729eaeb2231d49f0cdcf41619da5e9ca4`。本地实现及原有维护修改尚未提交。

## 已完成的课程范围

- 默认`LAB6=1`，32槽及独立guard内核栈，各启用hart循环扫描调度。EMBRYO准备完成后才发布RUNNABLE；同一槽不能在两核同时运行。
- 进程锁跨swtch交接；迁移后恢复当前hart的中断记账，不恢复原hart的tp。用户/内核时钟路径均可抢占；内核trap恢复被中断执行流的sepc/sstatus。
- fork独立复制用户代码、heap、stack、mmap及trapframe；父子返回值不同；分配失败不发布半成品并完整回滚。
- exit只发布ZOMBIE；wait成功复制32位int状态后释放动态资源并复用槽。无子进程为-1，wait(0)可回收，坏指针不消费僵尸。
- wait_lock协调父子关系、退出通知及孤儿过继。正常首进程收养孤儿；首进程故障/退出保留ZOMBIE到重启，其他进程继续调度。
- 通道sleep/wakeup、timer_wait、sleep(ntick)、睡眠锁竞争及所有者检查。条件检查与进入睡眠之间通过锁交接避免丢失唤醒。
- 新课程1–10号服务表；未知号失败，print_str有界安全复制，print_int按32位有符号输出。生产镜像不含内部200号探针或分配失败注入。

## 本次实际运行

宿主macOS，原生`riscv64-elf-` GCC/binutils、QEMU RISC-V virt和自带OpenSBI，130MiB内存。所有构建保留`-Wall -Werror`。各配置的构建命令、生成选项和串口日志位于`target/tests/`。

`make test-lab6`通过，摘要：[summary.json](../target/tests/lab6/summary.json)。九种场景均在1核、2核分别运行：

| 场景 | 验证内容 |
| --- | --- |
| 1 | 首进程getpid=1，分段打印完整hello字符串 |
| 2 | 连续两次fork，level-1/2/3输出次数为1/2/4 |
| 3 | 真正栈数组、heap、mmap复制内容及父子修改独立；wait得到PID与1234，状态前后哨兵不变 |
| 4 | sleep(30)至少30个共享tick；其他可运行任务在等待期间前进；wait(0)完成 |
| 5 | 无子进程、未知/高位调用号、非法字符串；RX页/跨缺页wait地址失败后可重试；普通用户访问及浮点故障只结束该任务；内存与节点恢复 |
| 6 | 32槽全部占用、额外fork失败；回收后40次连续复用；页及节点计数回到基线 |
| 7 | 4个无yield用户循环交替运行，整数寄存器模式恢复；长内核循环被timer抢占；睡眠锁真实阻塞竞争、非持有者检查 |
| 8 | 实际fork逐物理分配点注入失败，页/节点计数及源数据保持；父先退出后孤儿被PID1收养并wait回收 |
| 9 | 首进程非法访问后保留ZOMBIE，子进程继续执行并验证该状态 |

另通过：

- 1核/2核生产镜像默认演示（fork→sleep(30)→exit(1234)→wait）；符号检查确认无测试注入。
- 同目录切换测试镜像/生产镜像、1核/2核、Lab6/旧Lab5再返回Lab6；无变化重建不更新产物；非法核数/开关及互斥配置拒绝。
- QEMU串口输入回显在各场景继续工作。
- VF2生产镜像构建。

场景7本次记录：单核用户timer抢占12次、内核timer抢占6次、睡眠锁等待4次；双核调度hart位图3、用户timer抢占23次、内核timer抢占10次、迁移34次、睡眠锁等待5次。原始日志分别在`target/tests/lab6/hart1-case7/serial.log`和`hart2-case7/serial.log`。这些是执行路径证据，不是调度公平性或性能结论；次数随时序变化。

## 历史模式回归

以下入口全部通过，runner显式使用`LAB6=0`，保留其原ABI与场景：

- `make test-lab3`、`make test-lab4`、`make test-lab5`。

Lab4/5平台检查里的“单核应拒绝”现已明确限定历史模式；Lab6单核由新测试覆盖。Lab5无改动重建、平台切换、VF2 Image头及链接布局检查继续通过。宿主Linux MMIO探针因本次宿主为macOS跳过，与既有记录一致。

## 边界与待实测

- VF2仅构建，未连接实板，不能声称开发板的多hart调度/串口/定时/用户路径通过。
- 保存整数现场；用户浮点/向量关闭。不提供exec、文件系统、信号、COW或实时/公平份额保证。
- 首进程死亡后保留自身及其收养的僵尸。
- 助教内部遗留规格冲突及本地处理见[实施契约](LAB6_PLAN.md)，模块契约已同步；YAML解析、函数契约非空和差异格式检查通过。
