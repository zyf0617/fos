# 2026-10-30 现有功能复核与维护

## 结论与范围

状态：有条件通过。QEMU课程、竞赛控制和历史路径回归通过；VF2仅完成镜像构建，未进行实板运行。此次维护保留既有Lab6及竞赛实现，没有新增内核机制、性能实验或真实LLM负载。

工作分支为`lab6`，原有源码、规格和文档修改仍在本地；此次未提交、未推送。

## 发现与处理

1. `tests/`、`demos/`被改成隐藏目录，构建仍使用普通目录路径。复现结果：`make test-control`找不到脚本，`make build-contest`找不到演示源码。按用户明确要求恢复两个普通目录，保留内容；原有构建和测试入口恢复。
2. 原有源码指纹循环会跳过不存在的文件，测试输入缺失时可能留下不完整的源码身份记录。统一由`tests/test_lab5.py`的`source_fingerprint`处理：记录`src/`、构建文件、公共测试工具及调用者列出的必要输入；必要文件缺失或源码目录为空立即失败。控制、Lab6、旧RR与微基准源码身份记录复用此函数。
3. Lab6和控制验收现在比较开始、结束的源码指纹；两者不同则失败，不写入新的PASS摘要。Lab6摘要新增`source_sha256`，覆盖对应用户测试与寄存器测试源码。这里的指纹用于区分源码，不等同于Git提交，也不提供运行时镜像签名。
4. README中的旧模式说明仍写着`make test`默认Lab5，并有直接运行命令遗漏`LAB6=0`。已纠正这些命令，补充当前目录入口；后续开发计划的2026-10-23章节明确标为历史，避免覆盖当前Lab6状态。

## 本次验证

| 检查 | 结果 |
| --- | --- |
| `make test-control` | PASS，39次真实用户态运行，另含VF2构建 |
| `make test-lab6` | PASS，27次运行，另含普通/AEGIS的VF2构建 |
| `make test-lab3`、`make test-lab4`、`make test-lab5` | 全部PASS |
| `make test-agent`、`make test-process` | 全部PASS |
| `python3 tests/test_process.py --preempt` | PASS |
| `make test-rr`、`make test-groups` | 全部PASS |
| `make build-contest`、`make build-contest PLATFORM=vf2` | 全部PASS |
| `make run-contest` | 双核实际到达`contest demo PASS`，之后由检查脚本结束模拟器 |
| Python语法和导入、缺失输入/空源码拒绝、输入改变导致指纹变化 | PASS；在临时目录检查，没有修改项目源码来触发失败 |
| 微基准源码指纹入口 | 导入及指纹计算PASS，未重新运行性能实验 |
| `git diff --check` | PASS |

宿主为macOS，使用本机RISC-V工具链、QEMU virt及默认OpenSBI。Linux MMIO宿主探针按原测试条件跳过；跳过不记为通过。

此次命令日志保存在`target/review-20261030/`；各场景仍使用原`target/tests/`路径。Lab6和控制的`summary.json`已由此次复验重新生成。旧验收文档中的2026-10-29抢占/迁移次数保留为当时观测，不能当作此次运行计数。

## 后续优先项

- P1：连接VF2后复验同一演示、时钟、中断和多核路径；验收条件是实板日志，不以镜像构建替代。
- P1：首进程故障后的僵尸保留目前是明确边界，未来若需要长期运行，应先设计独立回收机制及故障恢复契约。
- P2：文件/exec和实际工具负载按课程依赖推进；组CPU预算、公平性和性能开销需要单独设计测量，当前回归不证明这些结论。
