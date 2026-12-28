# Lab 8：文件系统之数据组织与层次结构

本分支承接 `lab7`，在块缓存与位图管理之上构建索引节点、目录项与层次化路径解析。

## 主要实现

- **预置根目录的磁盘映像（`src/mkfs/`）**：格式化根目录（`inode 0`）及 `.`、`..`、`ABCD.txt`、`abcd.txt`。
- **索引节点（`src/kernel/fs/inode.c`）**：实现 `inode_cache`、`inode_rw`/`inode_get`/`inode_create`/`inode_dup`/`inode_lock`/`inode_unlock`/`inode_put`/`inode_delete`；支持直接、一级间接、二级间接块映射与递归释放；实现 `inode_read_data` 与 `inode_write_data`。
- **目录项与路径解析（`src/kernel/fs/dentry.c`）**：实现 `dentry_search`/`dentry_create`/`dentry_delete`/`dentry_print` 以及基于绝对路径的 `path_to_inode`、`path_to_parent_inode`。
- **字符串库扩展（`src/kernel/lib/utils.c`）**：新增 `strlen`。
- **验收测试**：`tests/test_lab8.py` 在 1/2 核上验证 inode 生命周期、大小文件读写（含二级间接块）、目录项增删查及多层路径解析。

## 常用命令

```sh
make build                      # 构建 QEMU 内核与 Lab 8 disk.img
make test-lab8                  # 运行 Lab 8 验收（等同 make test）
make build PLATFORM=vf2         # 构建 VisionFive2 内核镜像
```
