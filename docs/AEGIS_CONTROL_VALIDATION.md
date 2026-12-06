> 2026-11-03：竞赛build/run与控制验收启用`LAB6_REAPER=1`；正常有父僵尸继续等wait，无父僵尸由scheduler回收。新增管理者退出及槽复用不继承权限的场景6。最新结果见[回收增强](ORPHAN_REAPER.md)，下文39次运行数据为增强前历史记录。

# 竞赛原型：Lab6多核组配额管理与审计

> 2026-10-30复验通过：39次运行、VF2构建及独立`make run-contest`入口均通过。摘要指纹现在覆盖构建文件和测试工具，必要输入缺失或验收期间源码改变即失败。本轮范围见[维护复核](MAINTENANCE_2026-10-30.md)。

更新：2026-10-29。代码在`lab6`分支，本地修改未提交。目标为已有课程内核的“Agent Group资源配额与审计”原型，整体定位见[INIT](../INIT.md)，实施约束见[AEGIS_CONTROL_PLAN.md](AEGIS_CONTROL_PLAN.md)。

## 本轮形成的能力

原课程提供进程、页表、系统调用及锁的教学基础；此前个人实现已补齐Lab6、安全用户复制与资源回滚。本轮新增`agent/control.c`注册表、Lab6可信管理身份、用户态控制ABI、在线收紧、审计导出，以及独立竞赛演示；继续复用已有页预算与审计机制，没有把课程基础功能计作本轮改进。

| 竞赛问题 | 实现与可观察行为 |
| --- | --- |
| 一个工作负载派生多个进程，怎样聚合约束？ | 指定组spawn，普通fork继承同一组；页数/成员在同一组锁内整批预留 |
| 多个任务竞争剩余资源，怎样避免突破上限？ | 两个真实用户任务竞争组里最后一页，恰好一个成功；成功者保留映射直到已观察到对方的配额拒绝 |
| 子进程能否继承管理员身份或读取别组信息？ | 只有首进程manager=true；fork/spawn新槽均为false；任务只可查询本组，创建/管理/跨组/全局审计均被拒绝 |
| 正在运行的工作负载能否被收紧？ | 首进程可以减少页/成员上限和服务允许集合，不能扩权或低于当前含在途预留的用量 |
| 退出后是否真的回收？ | ZOMBIE继续占成员/页预算，wait成功才归还；之后可删除空组，旧组号失效 |
| 拒绝与失败能否解释？ | quota_denied、capability_denied、allocation_failed分别统计；审计记录拒绝、策略调整、组创建/删除、退出及回收 |

当前是可控用户程序模拟的Agent式任务派生与资源申请，不宣称已运行真实LLM、Shell工具链或文件/exec工作负载。

## 运行入口

```sh
make run-contest
make run-contest CPUNUM=1
make test-control
make build-contest PLATFORM=vf2
```

`run-contest`使用`LAB6=1 AEGIS=1 AEGIS_CONTROL=1 AEGIS_DEMO=1`，默认QEMU双核；产物独立保存到`target/contest/<platform>`。演示为生产接口负载，未启用故障注入或200号测试服务。

完整审计模式的关键输出：

```text
AegisOS: group quota and audit on Lab6
worker: page and member limits enforced
worker: management privilege denied
manager: wait restored group resources
manager: audit explains quota, denial and exit
contest demo PASS
```

演示创建8页/1成员组，spawn出的任务初占2页，mmap6页后恰好达到上限；下一次mmap和fork均拒绝，越权创建组也拒绝。子进程exit(1234)，父wait确认后查询组占用为0，再读取审计，验证2次配额拒绝、1次越权和1次退出，最后删除空组。

关闭审计时相同资源与权限保护继续生效，读取返回0条/0丢失，不要求审计证据输出。

## ABI、锁与资源所有权

默认课程仍为1–10号服务，关闭`AEGIS_CONTROL`时11号未知。启用后11号为控制入口，定义在`src/user/agent_control_abi.h`及`agent_control.h`。旧`LAB6=0 AGENT_SCHED=1`仍使用原13号接口及单启动hart组调度。

| 操作 | 许可与结果 |
| --- | --- |
| create(limits) | 仅管理者；复制24字节限制，成功返回正组号 |
| spawn(group) | 仅管理者；目标权限不得超过当前管理者允许集合，且管理者须有fork权限；父返回PID，子返回0 |
| status(group, out) | 任务可查自身，组号0为自身；管理者可查任意现存组；返回88字节version=1一致快照 |
| restrict(group, limits) | 仅管理者；只收紧，失败保留原策略 |
| remove(group) | 仅管理者；启动组不可删除，动态组须无成员、无页及无在途pin |
| audit(request) | 仅管理者；40字节请求，一次最多8条64字节事件，提供覆盖丢失数 |

动态注册表有3个组槽，加启动组共4组；每个新组最多64个用户数据页和32成员，实际进程总数仍受全局32槽限制。组是平面预算，不是父子层次化总预算。组号不复用，旧句柄不能操作新对象。

注册表锁保护live、pins及ID；查找持pin后释放锁，才调用资源复制、组锁或用户copy。删除须pins=0且组为空；锁顺序为注册表锁→组锁，不在注册表锁内拿进程锁。状态查询在组锁内复制后释放pin，再向用户copyout，避免用户指针失败留下锁或悬挂引用。

本轮修正了失败统计的缺口：attach页/成员拒绝现在增加quota_denied，并以未发布的尝试PID记录目标组拒绝；clone物理分配失败在全部回滚后增加allocation_failed，审计原因`AEGIS_ALLOC_CLONE=4`。元数据节点不足和配额拒绝不算物理分配失败。已有clone自检逐失败点检查两个计数，并验证资源/源内容保持。

审计成功读取不追加自身成功事件，避免“为了读完日志而不断制造日志”；失败仍记录。读取不消费服务器游标，用户复制失败可以同游标重试，已有前缀不保证撤销。全局环仍为64事件，覆盖时报告lost；未来游标返回0条/0丢失。

## 本轮验收证据

宿主macOS，原生RISC-V GCC/binutils与QEMU virt、自带OpenSBI、130MiB RAM，构建保留`-Wall -Werror`。

`make test-control`的30组场景均通过：**1/2 hart × 完整/仅失败/关闭审计 × 5类场景**。

1. 注册表耗尽与复用、无效/陈旧组号、参数宽度、非法指针、普通fork不继承管理权。
2. 精确8页边界、成员拒绝、未wait占用、wait后清零；6种管理越权拒绝。
3. 同组两个用户任务争用最后一页，恰好一次成功且峰值不超过5页；退出回收后计数为0。
4. 在线收紧页/成员及mmap权限，低于占用和扩权请求拒绝，任务不能恢复旧权限。
5. 审计容量/指针边界、90次失败事件造成覆盖、同游标重读、未来游标和零容量。

另通过6组独立演示（1/2 hart × 3审计配置），以及同目录控制开启→关闭→恢复的3次实际运行；无改动重建不更新产物，关闭后`agent_control`符号消失。所有控制测试与演示均不包含`proc_test_command`或`pmem_test_fail_after`。

共39次运行的配置、构建与原始串口记录见[summary.json](../target/tests/control/summary.json)及同目录子文件夹。摘要保存本次源码SHA256，区分源码变化后的结果；这不是提交版本号。

其他回归通过：`make test-lab6`、`make test-lab3`、`make test-lab4`、`make test-lab5`、`make test-agent`、`make test-process`、`make test-rr`、`make test-groups`。新控制平面的VF2演示镜像构建通过；Linux MMIO宿主探针在macOS跳过。

## 仍需独立完成

- VF2实板运行；当前只有镜像构建，不能作为板上多核/中断/计时结果。
- 文件系统/exec及真实工具负载；当前只有同一内嵌程序的fork，不支持启动不同ELF。
- 任务取消/组终止、层次化预算及管理员恢复；现有管理员只能收紧后续请求，不能撤销已经完成的分配或强行结束任务。无父僵尸回收已由可选LAB6_REAPER提供。
- 组级CPU公平性、CPU预算和机制开销；旧加权调度未迁移到新多核控制平面，本轮无性能或公平性结论。

下一里程碑以可用VF2实板上的同一演示及回归为先；课程文件/exec就绪后加入多阶段工具工作负载，再决定是否开展CPU组调度对照。该顺序继续围绕可复验的竞赛机制推进。
