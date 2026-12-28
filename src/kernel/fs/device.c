#include "mod.h"
#include "../lib/mod.h"
#include "../mem/mod.h"
#include "../proc/mod.h"
#include "../syscall/mod.h"

#if LAB9
static device_t device_table[N_DEVICE];

// /dev/stdin：行缓冲标准输入读取
static uint32 device_stdin_read(uint32 len, uint64 dst, bool is_user_dst)
{
    return cons_read(len, dst, is_user_dst);
}

// /dev/stdout：标准输出写入
static uint32 device_stdout_write(uint32 len, uint64 src, bool is_user_src)
{
    return cons_write(len, src, is_user_src);
}

// /dev/stderr：带 "ERROR: " 前缀的标准错误输出
static uint32 device_stderr_write(uint32 len, uint64 src, bool is_user_src)
{
    printf("ERROR: ");
    return cons_write(len, src, is_user_src);
}

// /dev/zero：持续输出零字节
static uint32 device_zero_read(uint32 len, uint64 dst, bool is_user_dst)
{
    uint32 read_len = 0;
    uint64 src = (uint64)pmem_alloc(true);
    if (src == 0)
        return 0;
    proc_t *p = myproc();

    while (read_len < len) {
        uint32 cut_len = MIN(len - read_len, (uint32)PGSIZE);
        if (is_user_dst) {
            if (uvm_copyout(p->pgtbl, dst, src, cut_len))
                break;
        } else {
            memmove((void *)dst, (const void *)src, cut_len);
        }
        dst += cut_len;
        read_len += cut_len;
    }

    pmem_free(src, true);
    return read_len;
}

// /dev/null：读取固定返回 0，写入丢弃并报告全部完成
static uint32 device_null_read(uint32 len, uint64 dst, bool is_user_dst)
{
    (void)len; (void)dst; (void)is_user_dst;
    return 0;
}

static uint32 device_null_write(uint32 len, uint64 src, bool is_user_src)
{
    (void)src; (void)is_user_src;
    return len;
}

// /dev/gpt0：按预设指令输出回应
static uint32 device_gpt0_write(uint32 len, uint64 src, bool is_user_src)
{
    char tmp[STR_MAXLEN + 1];
    proc_t *p = myproc();
    uint32 copy_len = len > STR_MAXLEN ? STR_MAXLEN : len;

    if (is_user_src) {
        if (uvm_copyin(p->pgtbl, (uint64)tmp, src, copy_len))
            return 0;
    } else {
        memmove(tmp, (const void *)src, copy_len);
    }
    tmp[copy_len] = '\0';

    if (copy_len == strlen("Hello") && strncmp(tmp, "Hello", copy_len) == 0) {
        printf("Hi, I am gpt0!\n");
    } else if (copy_len == strlen("Guess who I am") && strncmp(tmp, "Guess who I am", copy_len) == 0) {
        printf("Your procid is %d and name is %s.\n", p->pid, p->name);
    } else if (copy_len == strlen("How many free memory left") && strncmp(tmp, "How many free memory left", copy_len) == 0) {
        uint32 kernel_free_pages = 0, user_free_pages = 0;
        pmem_stat(&kernel_free_pages, &user_free_pages);
        printf("We have %d free pages in kernel space, %d free pages in user space!\n",
            kernel_free_pages, user_free_pages);
    } else if (copy_len == strlen("Good job") && strncmp(tmp, "Good job", copy_len) == 0) {
        printf("Thanks for your kind words!\n");
    } else {
        printf("Sorry, I can not understand it.\n");
    }

    return len;
}

// 在 device_table 中登记指定主设备号的名称与读写回调
static void device_register(uint32 index, const char *name,
    uint32 (*read)(uint32, uint64, bool),
    uint32 (*write)(uint32, uint64, bool))
{
    assert(index < N_DEVICE, "device_register: index out of range");
    memset(device_table[index].name, 0, MAXLEN_FILENAME);
    int nlen = strlen(name);
    if (nlen >= MAXLEN_FILENAME)
        nlen = MAXLEN_FILENAME - 1;
    memmove(device_table[index].name, name, (uint32)nlen);
    device_table[index].read = read;
    device_table[index].write = write;
}

// 确保磁盘中存在对应的设备节点文件
static void ensure_dev_node(char *path, uint16 major)
{
    inode_t *ip = path_to_inode(path);
    if (ip != NULL) {
        inode_put(ip);
        return;
    }
    ip = path_create_inode(path, INODE_TYPE_DIVICE, major, INODE_MINOR_DEFAULT);
    assert(ip != NULL, "device_init: cannot create device node");
    inode_put(ip);
}

// 初始化设备表并在 /dev 下补齐 6 个标准设备节点
void device_init(void)
{
    memset(device_table, 0, sizeof(device_table));

    device_register(INODE_MAJOR_STDIN,  "stdin",  device_stdin_read, NULL);
    device_register(INODE_MAJOR_STDOUT, "stdout", NULL,              device_stdout_write);
    device_register(INODE_MAJOR_STDERR, "stderr", NULL,              device_stderr_write);
    device_register(INODE_MAJOR_ZERO,   "zero",   device_zero_read,  NULL);
    device_register(INODE_MAJOR_NULL,   "null",   device_null_read,  device_null_write);
    device_register(INODE_MAJOR_GPT0,   "gpt0",   NULL,              device_gpt0_write);

    inode_t *dev = path_to_inode("/dev");
    if (dev == NULL) {
        dev = path_create_inode("/dev", INODE_TYPE_DIR, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);
        assert(dev != NULL, "device_init: cannot create /dev");
    }
    inode_put(dev);

    ensure_dev_node("/dev/stdin",  INODE_MAJOR_STDIN);
    ensure_dev_node("/dev/stdout", INODE_MAJOR_STDOUT);
    ensure_dev_node("/dev/stderr", INODE_MAJOR_STDERR);
    ensure_dev_node("/dev/zero",   INODE_MAJOR_ZERO);
    ensure_dev_node("/dev/null",   INODE_MAJOR_NULL);
    ensure_dev_node("/dev/gpt0",   INODE_MAJOR_GPT0);
}

// 校验主设备号及打开模式对应的读写回调是否存在
bool device_open_check(uint16 major, uint32 open_mode)
{
    if (major >= N_DEVICE)
        return false;
    if ((open_mode & FILE_OPEN_READ) && device_table[major].read == NULL)
        return false;
    if ((open_mode & FILE_OPEN_WRITE) && device_table[major].write == NULL)
        return false;
    return device_table[major].read != NULL || device_table[major].write != NULL;
}

// 分发设备读操作
uint32 device_read_data(uint16 major, uint32 len, uint64 dst, bool is_user_dst)
{
    if (major >= N_DEVICE || device_table[major].read == NULL)
        return 0;
    return device_table[major].read(len, dst, is_user_dst);
}

// 分发设备写操作
uint32 device_write_data(uint16 major, uint32 len, uint64 src, bool is_user_src)
{
    if (major >= N_DEVICE || device_table[major].write == NULL)
        return 0;
    return device_table[major].write(len, src, is_user_src);
}
#endif
