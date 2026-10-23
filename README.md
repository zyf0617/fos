# Lab 5：用户虚拟内存与系统调用

本分支在 Lab 4 基础上完成用户虚拟内存管理、统一系统调用接口及双平台（QEMU / VisionFive2）构建支持。

## 主要实现

- **系统调用表（0–7）**：`helloworld`、`copyin`、`copyout`、`copyinstr`、`brk`、`mmap`、`munmap`、`printf`；`a7` 为调用号，`a0`–`a5` 为参数，`a0` 为返回值。
- **安全用户内存复制**：逐页检查 `V/U/R/W` 权限，支持跨页复制与有界字符串复制，失败返回 `-1` 而不触发内核 panic；`printf` 最长输出 127 字节。
- **堆与栈管理**：`brk` 按字节维护堆顶并按页增减；合法栈区缺页可自动补齐全部中间页并重试原指令。
- **`mmap` / `munmap`**：维护按地址排序的已分配区间链与带锁的 256 节点池，支持自动首次适配、固定地址、同权限合并以及裁剪、拆分和跨段解除。
- **事务式分配与页表回收**：多页分配先在临时页表构建，失败完整回滚；缩堆和 `munmap` 同步回收空页表页。
- **页表复制与销毁**：保留内容与权限，用户物理页独立；用户故障后完整回收动态堆、栈和 `mmap` 资源，内核继续响应中断。
- **平台适配**：由 OpenSBI 选定的实际 `boot_hartid` 初始化并创建首个用户进程；QEMU 与 VF2 构建产物相互隔离。

## 构建与运行

```sh
make build PLATFORM=qemu
make run PLATFORM=qemu
make build PLATFORM=vf2
```

在 macOS 上可直接使用原生 RISC-V 工具链；使用课程解包工具链时先 `source ../env.sh`。QEMU 默认双 hart、130 MiB RAM，产物位于 `target/qemu/kernel/kernel-qemu.elf`。退出 QEMU：先按 `Ctrl-a`，再按 `x`。

## 验收测试

```sh
make test-lab5      # 等同 make test
make test-lab4
make test-lab3
```

也可按组运行：`python3 tests/test_lab5.py --group copy|heap-stack|mmap|pagetable|platform`。日志保存在 `target/tests/`。
