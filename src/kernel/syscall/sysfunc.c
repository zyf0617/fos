#include "mod.h"
#include "../proc/mod.h"

#define STRING_LIMIT 128
#define ARRAY_LIMIT 64

#if !LAB6
uint64 sys_helloworld(void)
{
    printf("proczero: hello world!\n");
    return 0;
}
uint64 sys_copyin(void)
{
    uint64 count = arg_raw(1);
    if (count > ARRAY_LIMIT) return (uint64)-1;
    int data[ARRAY_LIMIT];
    if (uvm_copyin(myproc()->pgtbl, (uint64)data, arg_raw(0), count * sizeof(int)))
        return (uint64)-1;
    for (uint32 i = 0; i < count; i++) printf("copyin[%d]=%d\n", i, data[i]);
    return 0;
}
uint64 sys_copyout(void)
{
    const int data[] = {1, 2, 3, 4, 5};
    return uvm_copyout(myproc()->pgtbl, arg_raw(0), (uint64)data, sizeof(data)) ? (uint64)-1 : 5;
}
uint64 sys_copyinstr(void)
{
    char text[STRING_LIMIT];
    if (arg_str(0, text, sizeof(text))) return (uint64)-1;
    printf("%s\n", text);
    return 0;
}
#endif

uint64 sys_printf(void)
{
    char text[STRING_LIMIT];
    if (arg_str(0, text, sizeof(text))) return (uint64)-1;
    uint64 count = 0;
    while (text[count]) count++;
    printf("%s", text);
    return count;
}

uint64 sys_brk(void)
{
    proc_t *p = myproc();
    uint64 next = arg_raw(0), old = p->heap_top;
    if (!next) return old;
    if (next < USER_HEAP_BASE || next > MMAP_BEGIN) return (uint64)-1;
    uint64 delta = next > old ? next - old : old - next;
    if (delta > 0xfffffffful) return (uint64)-1;
    uint64 result = next >= old ? uvm_heap_grow(p->pgtbl, old, (uint32)delta, PTE_R | PTE_W)
                                : uvm_heap_ungrow(p->pgtbl, old, (uint32)delta);
    if (!result) return (uint64)-1;
    p->heap_top = result;
    return result;
}

static bool page_length(uint64 length)
{
    return length && length <= 0xfffffffful && length % PGSIZE == 0;
}

uint64 sys_mmap(void)
{
    uint64 length = arg_raw(1);
    if (!page_length(length)) return 0;
    return uvm_mmap(arg_raw(0), (uint32)(length / PGSIZE), PTE_R | PTE_W);
}

uint64 sys_munmap(void)
{
    uint64 length = arg_raw(1);
    if (!page_length(length)) return (uint64)-1;
    return (uint64)uvm_munmap(arg_raw(0), (uint32)(length / PGSIZE));
}

#if LAB7 && !LAB9
extern super_block_t sb;

// 分配一个空闲数据块，返回全局块号
uint64 sys_alloc_block(void) { return bitmap_alloc_block(); }
// 释放指定数据块
uint64 sys_free_block(void)
{
    uint32 block_num = 0;
    arg_uint32(0, &block_num);
    bitmap_free_block(block_num);
    return 0;
}
// 分配一个空闲 inode，返回编号
uint64 sys_alloc_inode(void) { return bitmap_alloc_inode(); }
// 释放指定 inode
uint64 sys_free_inode(void)
{
    uint32 inode_num = 0;
    arg_uint32(0, &inode_num);
    bitmap_free_inode(inode_num);
    return 0;
}
// 打印位图：0 为数据位图，1 为 inode 位图，非法参数返回 -1
uint64 sys_show_bitmap(void)
{
    uint32 choose_bitmap = 0;
    arg_uint32(0, &choose_bitmap);
    if (choose_bitmap == 0)
        bitmap_print(true);
    else if (choose_bitmap == 1)
        bitmap_print(false);
    else
        return (uint64)-1;
    return 0;
}
// 获取指定块号对应的 buffer 指针，越界返回 -1
uint64 sys_get_block(void)
{
    uint32 block_num = 0;
    arg_uint32(0, &block_num);
    if (block_num >= sb.total_blocks)
        return (uint64)-1;
    return (uint64)buffer_get(block_num);
}
// 将 buffer 数据复制到用户空间，失败返回 -1
uint64 sys_read_block(void)
{
    uint64 addr_buf = 0, addr_data = 0;
    arg_uint64(0, &addr_buf);
    arg_uint64(1, &addr_data);
    buffer_t *buf = (buffer_t *)addr_buf;
    if (buf == NULL || buf->data == NULL)
        return (uint64)-1;
    return uvm_copyout(myproc()->pgtbl, addr_data, (uint64)buf->data, BLOCK_SIZE) ? (uint64)-1 : 0;
}
// 从用户空间复制数据到 buffer 并写回磁盘，失败返回 -1
uint64 sys_write_block(void)
{
    uint64 addr_buf = 0, addr_data = 0;
    arg_uint64(0, &addr_buf);
    arg_uint64(1, &addr_data);
    buffer_t *buf = (buffer_t *)addr_buf;
    if (buf == NULL || buf->data == NULL)
        return (uint64)-1;
    if (uvm_copyin(myproc()->pgtbl, (uint64)buf->data, addr_data, BLOCK_SIZE))
        return (uint64)-1;
    buffer_write(buf);
    return 0;
}
// 归还 buffer 引用并释放其睡眠锁，空指针返回 -1
uint64 sys_put_block(void)
{
    uint64 addr_buf = 0;
    arg_uint64(0, &addr_buf);
    if (addr_buf == 0)
        return (uint64)-1;
    buffer_put((buffer_t *)addr_buf);
    return 0;
}
// 打印活跃/非活跃缓冲链表状态
uint64 sys_show_buffer(void) { buffer_print_info(); return 0; }
// 回收非活跃链表中最多 buffer_count 个缓冲数据页
uint64 sys_flush_buffer(void)
{
    uint32 buffer_count = 0;
    arg_uint32(0, &buffer_count);
    buffer_freemem(buffer_count);
    return 0;
}
#endif

#if LAB9
// 将 uint32 的错误哨兵 (uint32)-1 符号扩展为 (uint64)-1，供用户态统一判错
static inline uint64 ret_u32(uint32 val)
{
    return val == (uint32)-1 ? (uint64)-1 : (uint64)val;
}

// 在当前进程打开文件表中分配最小空闲 fd，失败返回 (uint32)-1
static uint32 alloc_fd(file_t *file)
{
    proc_t *p = myproc();
    for (uint32 i = 0; i < N_OPEN_FILE_PER_PROC; i++) {
        if (p->open_file[i] == NULL) {
            p->open_file[i] = file;
            return i;
        }
    }
    return (uint32)-1;
}

// 执行 ELF 程序替换当前进程，参数超出 ELF_MAXARGS 时直接失败
uint64 sys_exec(void)
{
    char path[STRING_LIMIT];
    if (arg_str(0, path, sizeof(path)))
        return (uint64)-1;

    uint64 uargv = 0;
    arg_uint64(1, &uargv);

    char *argv_buf = pmem_alloc(true);
    if (argv_buf == NULL)
        return (uint64)-1;

    char *argv[ELF_MAXARGS + 1];
    memset(argv, 0, sizeof(argv));

    int ret = -1;
    if (uargv != 0) {
        pgtbl_t pgtbl = myproc()->pgtbl;
        for (int i = 0; i <= ELF_MAXARGS; i++) {
            uint64 uarg = 0;
            if (uvm_copyin(pgtbl, (uint64)&uarg, uargv + (uint64)i * sizeof(uint64), sizeof(uint64)))
                goto out;
            if (uarg == 0) {
                argv[i] = NULL;
                break;
            }
            if (i == ELF_MAXARGS)
                goto out;
            char *dst = argv_buf + i * ELF_MAXARG_LEN;
            if (uvm_copyin_str(pgtbl, (uint64)dst, uarg, ELF_MAXARG_LEN))
                goto out;
            argv[i] = dst;
        }
    }

    ret = proc_exec(path, argv);

out:
    pmem_free((uint64)argv_buf, true);
    return (uint64)ret;
}

// 打开或创建文件，成功返回 fd，失败返回 -1
uint64 sys_open(void)
{
    char path[STRING_LIMIT];
    uint32 open_mode = 0;
    if (arg_str(0, path, sizeof(path)))
        return (uint64)-1;
    arg_uint32(1, &open_mode);

    file_t *file = file_open(path, open_mode);
    if (file == NULL)
        return (uint64)-1;

    uint32 fd = alloc_fd(file);
    if (fd == (uint32)-1) {
        file_close(file);
        return (uint64)-1;
    }
    return fd;
}

// 关闭指定 fd 对应的文件，成功返回 0，失败返回 -1
uint64 sys_close(void)
{
    uint32 fd = 0;
    file_t *file = NULL;
    if (arg_fd(0, &fd, &file) < 0)
        return (uint64)-1;
    myproc()->open_file[fd] = NULL;
    file_close(file);
    return 0;
}

// 从 fd 读取最多 len 字节到用户缓冲，失败返回 0
uint64 sys_read(void)
{
    file_t *file = NULL;
    uint32 len = 0;
    uint64 addr = 0;
    if (arg_fd(0, NULL, &file) < 0)
        return 0;
    arg_uint32(1, &len);
    arg_uint64(2, &addr);
    return file_read(file, len, addr, true);
}

// 向 fd 写入最多 len 字节用户数据，失败返回 0
uint64 sys_write(void)
{
    file_t *file = NULL;
    uint32 len = 0;
    uint64 addr = 0;
    if (arg_fd(0, NULL, &file) < 0)
        return 0;
    arg_uint32(1, &len);
    arg_uint64(2, &addr);
    return file_write(file, len, addr, true);
}

// 调整文件读写偏移量，失败返回 -1
uint64 sys_lseek(void)
{
    file_t *file = NULL;
    uint32 offset = 0, flag = 0;
    if (arg_fd(0, NULL, &file) < 0)
        return (uint64)-1;
    arg_uint32(1, &offset);
    arg_uint32(2, &flag);
    return ret_u32(file_lseek(file, offset, flag));
}

// 复制文件描述符并递增底层 file 引用计数，失败返回 -1
uint64 sys_dup(void)
{
    file_t *file = NULL;
    if (arg_fd(0, NULL, &file) < 0)
        return (uint64)-1;
    uint32 new_fd = alloc_fd(file);
    if (new_fd == (uint32)-1)
        return (uint64)-1;
    file_dup(file);
    return new_fd;
}

// 查询文件元数据并拷回用户空间，成功返回 0，失败返回 -1
uint64 sys_fstat(void)
{
    file_t *file = NULL;
    uint64 addr = 0;
    if (arg_fd(0, NULL, &file) < 0)
        return (uint64)-1;
    arg_uint64(1, &addr);
    return ret_u32(file_get_stat(file, addr));
}

// 枚举可读目录 fd 中的全部有效目录项，返回写入字节数，失败返回 -1
uint64 sys_get_dentries(void)
{
    file_t *file = NULL;
    uint64 addr = 0;
    uint32 buf_len = 0;
    if (arg_fd(0, NULL, &file) < 0)
        return (uint64)-1;
    if (!file->readable)
        return (uint64)-1;
    arg_uint64(1, &addr);
    arg_uint32(2, &buf_len);

    inode_t *ip = file->ip;
    inode_lock(ip);
    if (ip->disk_info.type != INODE_TYPE_DIR) {
        inode_unlock(ip);
        return (uint64)-1;
    }
    uint32 ret = dentry_transmit(ip, addr, buf_len, true);
    inode_unlock(ip);
    return ret_u32(ret);
}

// 创建新目录，成功返回 0，失败返回 -1
uint64 sys_mkdir(void)
{
    char path[STRING_LIMIT];
    if (arg_str(0, path, sizeof(path)))
        return (uint64)-1;
    inode_t *ip = path_create_inode(path, INODE_TYPE_DIR, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);
    if (ip == NULL)
        return (uint64)-1;
    inode_put(ip);
    return 0;
}

// 切换当前进程工作目录，失败返回 -1
uint64 sys_chdir(void)
{
    char path[STRING_LIMIT];
    if (arg_str(0, path, sizeof(path)))
        return (uint64)-1;
    inode_t *ip = path_to_inode(path);
    if (ip == NULL)
        return (uint64)-1;
    inode_lock(ip);
    if (ip->disk_info.type != INODE_TYPE_DIR) {
        inode_unlock(ip);
        inode_put(ip);
        return (uint64)-1;
    }
    inode_unlock(ip);

    proc_t *p = myproc();
    inode_t *old = p->cwd;
    p->cwd = ip;
    if (old != NULL)
        inode_put(old);
    return 0;
}

// 打印当前进程工作目录的绝对路径，失败返回 -1
uint64 sys_print_cwd(void)
{
    char buf[STRING_LIMIT + 1];
    uint32 off = inode_to_path(myproc()->cwd, buf, sizeof(buf));
    if (off == (uint32)-1)
        return (uint64)-1;
    printf("%s\n", buf + off);
    return 0;
}

// 为已有文件创建硬链接，成功返回 0，失败返回 -1
uint64 sys_link(void)
{
    char old_path[STRING_LIMIT], new_path[STRING_LIMIT];
    if (arg_str(0, old_path, sizeof(old_path)) || arg_str(1, new_path, sizeof(new_path)))
        return (uint64)-1;
    return ret_u32(path_link(old_path, new_path));
}

// 解除指定路径的硬链接，成功返回 0，失败返回 -1
uint64 sys_unlink(void)
{
    char path[STRING_LIMIT];
    if (arg_str(0, path, sizeof(path)))
        return (uint64)-1;
    return ret_u32(path_unlink(path));
}
#endif
