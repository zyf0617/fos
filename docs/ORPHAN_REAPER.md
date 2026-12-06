# 首进程退出后的孤儿回收增强

日期：2026-11-03。实现针对当前Lab6多hart路径；不替换LAB6=0的历史生命周期实现。

## 退出后的状态如何处理

退出的进程仍先进入ZOMBIE。这个状态保存退出码，保证父进程能通过wait取走结果；不能将所有ZOMBIE立即自动删除。

| 情况 | 课程默认LAB6_REAPER=0 | 增强LAB6_REAPER=1 |
| --- | --- | --- |
| 存活父进程的子进程退出 | 保留资源和退出码，wait成功后回收 | 相同；坏wait指针不消费僵尸 |
| 首进程存活时出现孤儿 | 过继给首进程，等待其wait | 相同 |
| 首进程正常退出或用户故障 | 保留首进程及其收养的僵尸到重启 | 撤销首进程收养身份，scheduler安全回收无父僵尸 |
| 首进程退出后的新孤儿 | 仍指向死亡首进程 | parent=NULL，运行到退出后自动回收 |
| 最后一个用户进程退出 | 可能留下无人回收的资源 | 无用户任务时scheduler仍完成回收，并继续处理时钟/串口 |

普通运行可使用`make run LAB6_REAPER=1`；`make build-contest`和`make run-contest`固定开启。非法开关值或LAB6=0与LAB6_REAPER=1的组合由构建拒绝；同目录切换模式会重建。

## 实现与锁顺序

- `scheduler.c`的增强仅在LAB6_REAPER=1编译。首进程退出时在wait_lock内将proczero置NULL，再过继直接子进程。后续不会把孤儿指向复用后的原PID1槽。
- 原子提示位orphan_reap_pending由退出/过继在wait_lock下设置。scheduler只在提示为真时获取wait_lock并扫描；无工作时不重复扫描和申请wait_lock。
- 回收遵循wait_lock→目标槽锁。只回收parent=NULL且state=ZOMBIE的槽；有存活父进程的僵尸永不被此路径消费。
- 退出者持槽锁跨swtch切到调度栈；原scheduler先清空cpu.proc再解锁。其他hart的回收者必须等到槽锁可取得后才销毁资源，避免释放仍在执行的用户地址空间或内核栈调用现场。
- 统一复用proc_free/proc_release_resources，释放用户页、页表页、trapframe、mmap节点及组预留；预映射内核栈仍保留给槽复用。回收提示在wait_lock内消费，后续退出再次设置提示，避免丢失后来的工作。
- 不增加用户进程、不创建新管理员；proc_alloc仍把复用槽manager置false。已有exit/detach审计继续记录生命周期。

## 针对性验证

Lab6新增场景在1/2 hart运行，并分别覆盖未开启和开启AEGIS的增强镜像：

1. 场景10：首进程正常退出；回收已有僵尸、晚退出的孤儿及其后续子进程，页面/页表/mmap计数回到单个观察者基线。
2. 场景11：首进程非法访问；验证同样的回收与其他任务继续执行。
3. 场景10/11同时确认：存活父进程的子退出码1234仍可wait；RX页输出失败后仍可重试；连续40次fork/wait后计数不变，覆盖原PID1槽复用。
4. 场景12：最后一个用户进程申请动态mmap后退出；仅在测试镜像编译的检查确认所有槽UNUSED，内核页/用户页/节点计数回到创建首进程前；随后仍观察到第三个时钟滴答。生产镜像不含该探针。
5. 原场景9仍在关闭增强时验证课程规定的首进程ZOMBIE保留。

生产控制场景6不启用测试探针：首管理进程退出后，子任务查询同组计数恢复为1成员/2页；子任务及40次复用槽的新子进程均无法创建组或使用管理派生，正常fork/wait仍取得1234。该场景覆盖1/2 hart与完整/仅失败/关闭三种审计配置。

配置切换测试同时覆盖增强开/关，确认产物随配置重建。Lab6每次运行按场景分别保存日志，修复原toggle的serial.log覆盖问题，摘要要求全部日志路径互异且存在。

## 验证结果

以下命令已在macOS、RISC-V工具链、QEMU virt/OpenSBI环境实际完成：

| 命令 | 结果 |
| --- | --- |
| `make test-lab6` | PASS |
| `make test-control` | PASS |
| `make test-lab3` | PASS |
| `make test-lab4` | PASS |
| `make test-lab5` | PASS |
| `make test-agent` | PASS |
| `make test-process` | PASS |
| `python3 tests/test_process.py --preempt` | PASS |
| `make test-rr` | PASS |
| `make test-groups` | PASS |
| `make build-contest` | PASS |
| `make build-contest PLATFORM=vf2` | PASS |

Lab6摘要保留41份互异且存在的运行日志（另外实际执行一次旧Lab5切换回归）；控制摘要保留45份运行日志。Lab6源码指纹为`3c62cef21cabb74820f4fd44ee38442742c0b730b70233e42c17dbece3ca4731`，控制指纹为`c1b19b77f1934c958a43c2c15d49f624b05d494bef4ede89e3813310084e8c03`，均由验收开始/结束的一致性检查确认。

另完成关闭增强的对照：相同场景10在LAB6_REAPER=0时触发预期的用户资源恢复断言失败，确认新增用例能检出原来的回收缺口。这个预期失败单独保存在negative-control.json，不混入通过场景。生产增强镜像不包含最后用户资源检查探针；Python语法、23份YAML解析和git diff --check通过。

原始命令输出及对照记录在[target/reaper-review-20261103](../target/reaper-review-20261103/)，逐场景串口日志由[Lab6摘要](../target/tests/lab6/summary.json)及[控制摘要](../target/tests/control/summary.json)索引。Linux MMIO宿主探针在macOS按原规则跳过，未计为通过；VF2只构建、未上板。原有未提交工作保留，本轮未提交或推送。

## 范围限制

此增强解决无人回收的僵尸占用，不是完整服务恢复。它不自动重启init、转移管理员身份或重启任务。原管理员创建的空组仍保留在固定注册表中，无存活管理员可再管理；进程页/成员预算仍会归还。长期运行中的主动任务取消、组删除策略及管理员恢复需要独立设计。VF2仍只验证构建，未进行实板运行；本轮没有性能、公平性或真实LLM负载结论。
