# Lab 9：文件系统之文件管理与全系统整合

本分支承接 `lab8`，完成文件抽象、设备文件、行缓冲控制台、进程打开文件表与工作目录、`proc_exec` ELF 加载及 1–22 号系统调用的全系统整合。

## 主要实现

- **行缓冲控制台（`src/kernel/lib/console.c`）**：实现 `cons_init`/`cons_read`/`cons_write`/`cons_edit`，接入 `print.c` 与 `uart.c`。
- **内存接口扩展（`src/kernel/mem/`）**：新增 `pmem_stat`；`uvm_heap_grow` 支持按段权限参数 `flag` 映射（`.text` 为 `R|X`，`.data`/`.bss` 为 `R|W`）。
- **文件系统与设备文件（`src/kernel/fs/`）**：
  - `dentry.c`：支持相对路径解析、`dentry_search_2`、`dentry_transmit`、`inode_to_path`、`path_create_inode`、`path_link`、`path_unlink`。
  - `device.c`：注册并初始化 `/dev/stdin`、`/dev/stdout`、`/dev/stderr`、`/dev/zero`、`/dev/null`、`/dev/gpt0`。
  - `fs.c`：实现 `file_init`/`file_alloc`/`file_open`/`file_close`/`file_read`/`file_write`/`file_lseek`/`file_dup`/`file_get_stat`。
- **进程与 ELF 加载（`src/kernel/proc/`）**：进程结构新增 `name`、`cwd`、`open_file[10]`，在 `proc_first_return`/`proc_fork`/`proc_exit` 中管理生命周期；在 `exec.c` 中实现 `proc_exec` 安全切换地址空间与参数栈。
- **用户态与 `mkfs`**：新增 `user_test.ld` 与 `src/user/{syscall.c, help.h, help.c, test_1.c..test_4.c}`，`initcode.c` 通过 `fork + exec + wait` 启动测试程序；`mkfs` 自动将用户 ELF 写入根目录。

## 系统调用表（1–22）

| 编号 | 服务 | 编号 | 服务 | 编号 | 服务 |
| --- | --- | --- | --- | --- | --- |
| 1 | `brk` | 9 | `exec` | 17 | `get_dentries` |
| 2 | `mmap` | 10 | `open` | 18 | `mkdir` |
| 3 | `munmap` | 11 | `close` | 19 | `chdir` |
| 4 | `fork` | 12 | `read` | 20 | `print_cwd` |
| 5 | `wait` | 13 | `write` | 21 | `link` |
| 6 | `exit` | 14 | `lseek` | 22 | `unlink` |
| 7 | `sleep` | 15 | `dup` | | |
| 8 | `getpid` | 16 | `fstat` | | |

## 常用命令

```sh
make build                              # 构建 QEMU 内核、用户程序与 disk.img
make run                                # 启动默认演示（test_1）
make run LAB9_TEST_NAME=test_2          # 运行指定测试程序（test_1..test_4）
make test-lab9                          # 运行 1/2 核全套验收（等同 make test）
make build PLATFORM=vf2                 # 构建 VisionFive2 内核镜像
```
