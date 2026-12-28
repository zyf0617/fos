# Lab 7：文件系统之磁盘管理

本分支承接 `lab6`，在多进程调度与生命周期基础上构建文件系统底层基础设施。

## 主要实现

- **磁盘映像构建（`src/mkfs/`）**：按 `[ superblock | inode bitmap | inode region | data bitmap | data region ]` 布局生成 5GB 稀疏 `disk.img`（`BLOCK_SIZE = 4096`，`N_INODE = 65536`，`N_DATA_BLOCK = 5 * 512 * 512`）。
- **块设备驱动与内核适配（`src/kernel/fs/virtio.c`, `sdio.c`）**：接入 QEMU `virtio-blk` 与 VisionFive2 `sdio` 驱动；在 `kvm_init` 中映射磁盘 MMIO 寄存器，`vm_getpte` 支持 `NULL` 表示内核页表；PLIC 与 `trap_kernel.c` 启用并分发磁盘中断；`main.c` 初始化磁盘驱动。
- **双链表 LRU 缓冲缓存（`src/kernel/fs/buf.c`）**：维护 `active` / `inactive` 双向循环链表，数据页按需从物理内存池分配并支持 `buffer_freemem` 回收；通过 `sleeplock` 保护块数据读写，在首进程 `proc_first_return` 中调用 `fs_init()` 读取并校验超级块。
- **位图管理（`src/kernel/fs/bitmap.c`）**：基于缓冲系统实现 `bitmap_alloc_block`、`bitmap_alloc_inode`、`bitmap_free_block`、`bitmap_free_inode` 与 `bitmap_print`。
- **新增系统调用（11–21）**：`alloc_block`、`free_block`、`alloc_inode`、`free_inode`、`show_bitmap`、`get_block`、`read_block`、`write_block`、`put_block`、`show_buffer`、`flush_buffer`。

## 常用命令

```sh
make build                      # 构建 QEMU 内核与 disk.img
make run                        # 运行默认 Lab 7 演示
make test-lab7                  # 运行 1/2 核超级块、位图及 LRU 缓冲验收（等同 make test）
make build PLATFORM=vf2         # 构建 VisionFive2 内核镜像（含 sdio 驱动）
make test-lab6                  # 回归验证 Lab 6
```
