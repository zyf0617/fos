# Lab 6 实施与契约

来源：助教 `course/lab6` 提交 `7effc11729eaeb2231d49f0cdcf41619da5e9ca4`，2026-10-29核对。
基线：个人Lab5及已有可选单hart生命周期扩展。分支`lab6`携带原有未提交文档和测试修改；原始差异备份在`target/lab6-prechange/`。

## 规格冲突的处理

- 新design/patch要求QEMU 1/2 hart，覆盖遗留toolchain的固定双hart要求；默认2。VF2保留原平台布局及boot_hartid约定，实板单独验收。
- process规格要求EMBRYO，但模板枚举没有：增加不可调度的EMBRYO，完整初始化后才发布RUNNABLE。
- wait复制32位int退出码，覆盖预研扩展的64位状态；非法地址不消费僵尸。
- 正常首进程收养孤儿；首进程死亡保留ZOMBIE到重启，不panic，不新建reaper。
- 2026-11-03新增可选增强`LAB6_REAPER=1`，由scheduler安全回收无父僵尸；上述课程默认规则仍保留。竞赛入口启用增强，详细锁序及验收见[回收说明](ORPHAN_REAPER.md)。
- 共享tick仅启动hart递增，兼容OpenSBI任选启动hart；QEMU通常hart0。每个hart均可调度和抢占。

## 实施顺序

1. 进程表、进程锁及wait_lock、每槽内核栈，接入各hart调度器。
2. fork/exit/wait、孤儿过继、可迁移的锁/中断交接。
3. 通道睡眠唤醒、timer_wait、睡眠锁。
4. 用户/内核trap的安全抢占，新编号1–10及默认演示。
5. QEMU 1/2 hart课程四例、并发/异常/资源回滚、旧实验回归、VF2构建。

## 运行层与资源层

资源复制/销毁沿用`proc.c`，`proc_t`只保存独占资源；`scheduler.c`的固定槽另外持有锁、状态、父指针、PID、退出码及睡眠通道，避免资源回滚清零仍被持有的锁。`proc_alloc`预留EMBRYO并上锁返回；复制/首次构造准备资源；发布时设置独立栈及首次返回入口。

锁顺序：wait_lock先于任一进程锁。scheduler持进程锁跨swtch，进程返回后释放；proc_sched只允许持自己进程锁、noff=1、SIE=0且不为RUNNING。恢复时重新读取mycpu，将原中断状态还给当前hart。每个进程至多在一个hart RUNNING。

sleep调用者持条件锁，先取得进程锁再释放条件锁，发布通道及SLEEPING并切走；恢复后清通道、释放进程锁、重新取得条件锁。wakeup只使同通道SLEEPING变RUNNABLE。exit在wait_lock内过继/通知，再持自身锁发布ZOMBIE；wait确认copyout成功后才释放子资源和复用槽。内核栈始终由槽持有。

只保存整数现场，用户FS/VS关闭。内核trap切换后恢复本进程保存的sepc/sstatus，但不得恢复旧hart的tp。内核时钟抢占仅发生在有RUNNING进程且无自旋锁时；中断处理本身不睡眠。

默认LAB6=1；历史实验和预研扩展显式LAB6=0，保留原ABI及测试。两种调度层互斥，切换配置强制重建。

## 课件与实现对应（2026-11-03核对）

| 课件内容 | 当前实现位置 | 可观察结果 |
| --- | --- | --- |
| 第3—4页：上下文切换，创建与调度分开 | `src/kernel/proc/swtch.S`、`scheduler.c`中的`proc_publish_first/proc_scheduler/proc_sched` | 首进程先成为RUNNABLE，各hart扫描后才运行；单核、双核测试通过 |
| 第5页：fork及父子关系 | `scheduler.c`中的`fork_into/proc_fork`，`proc.c`中的资源复制 | 两次fork得到4个进程；堆/栈/mmap数据相同且后续修改独立 |
| 第6页：wait/exit及睡眠唤醒 | `scheduler.c`中的`proc_wait/proc_exit/proc_sleep/proc_wakeup`，`trap/timer.c` | 子进程先成为ZOMBIE，父进程wait得到PID和1234后回收；睡眠期间其他任务继续 |
| 第7—8页：时钟抢占 | `trap/trap_user.c`、`trap/trap_kernel.c`中的timer分支 | 无主动yield的用户循环及内核循环均被抢占后继续执行 |
| 指导书补充：睡眠锁 | `src/kernel/lock/sleeplock.c` | 竞争者阻塞，释放后继续争用，持有者身份检查通过 |

课件中的“零号进程”是首进程的习惯称呼；本实验的`proczero`实际PID为1。连续n次无条件fork且全部成功时，总进程数是2^n，新增子进程数是2^n−1。

## 本实验中的spec开发

spec是specification，即“规格说明”。助教`spec/design.yaml`说明通过学生契约驱动代码生成，`spec/patches/lab6.yaml`要求先表达状态、锁交接、资源生命周期和失败行为，再根据生成结果修正规格。实际工作顺序是：理解要求，补全规格，依据规格实现或让AI生成代码，运行测试，对照结果修正规格或实现。

本仓库的三层规格各有用途：

- `spec/design.yaml`：整个系统本阶段的目标、共同规则及不做的功能。
- `spec/modules/*.yaml`：每个模块的完整现行约定，包括状态、规则与函数契约。
- `spec/patches/lab6.yaml`：Lab6相对前一阶段新增什么，以及怎样验收。

函数契约中的`pre`表示调用前必须满足什么，`effects`表示会修改什么状态或资源，`post`表示完成后保证什么。函数名及字段写成YAML，里面的具体约定可以用中文表达。

例如，`proc_wait(address)`需要明确：

- `pre`：当前有进程，调用者没有持有自旋锁。
- `effects`：查找自己的子进程；有僵尸时向合法用户地址写入恰好4字节退出码，成功后回收；有孩子但都未退出时进入睡眠。
- `post`：成功返回子PID；没有孩子返回−1；地址非法返回−1并保留僵尸，让用户可以换合法地址重试；`address=0`允许不接收退出码而直接回收。

这些约定直接对应测试：状态码1234能否读到，旁边的变量是否被意外覆盖，坏地址失败后能否重试，以及等待时其他进程能否继续运行。只写“实现wait”无法表达这些边界。实际契约见`spec/modules/process.yaml`，对应运行用例见`tests/lab6_user.c`中的场景3、4、5。

YAML本身不会自动生成程序；需要由人或AI读取规格并完成实现，也仍然需要编译和运行测试。规格的作用是把预期行为写到足以检查的程度。
