#include "mod.h"
#include "../lib/mod.h"
#include "../mem/mod.h"

#if LAB7
super_block_t sb; /* 超级块 */

#if LAB9
static file_t file_table[N_FILE];
static spinlock_t lk_file_table;

// 初始化全局打开文件表与保护锁
void file_init(void)
{
    spinlock_init(&lk_file_table, "file_table");
    memset(file_table, 0, sizeof(file_table));
}

// 从 file_table 分配一个空闲 file 项并置 ref = 1，耗尽返回 NULL
file_t *file_alloc(void)
{
    spinlock_acquire(&lk_file_table);
    for (int i = 0; i < N_FILE; i++) {
        if (file_table[i].ref == 0) {
            file_table[i].ref = 1;
            file_table[i].ip = NULL;
            file_table[i].readable = false;
            file_table[i].writbale = false;
            file_table[i].offset = 0;
            spinlock_release(&lk_file_table);
            return &file_table[i];
        }
    }
    spinlock_release(&lk_file_table);
    return NULL;
}

// 按指定模式打开（或创建）文件，校验目录写与设备权限，失败返回 NULL
file_t *file_open(char *path, uint32 open_mode)
{
    if (path == NULL || path[0] == '\0')
        return NULL;

    inode_t *ip = path_to_inode(path);
    if (ip == NULL) {
        if (open_mode & FILE_OPEN_CREATE)
            ip = path_create_inode(path, INODE_TYPE_DATA, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);
        if (ip == NULL)
            return NULL;
    }

    inode_lock(ip);
    if (ip->disk_info.type == INODE_TYPE_DIR && (open_mode & FILE_OPEN_WRITE)) {
        inode_unlock(ip);
        inode_put(ip);
        return NULL;
    }
    if (ip->disk_info.type == INODE_TYPE_DIVICE &&
        !device_open_check((uint16)ip->disk_info.major, open_mode)) {
        inode_unlock(ip);
        inode_put(ip);
        return NULL;
    }
    inode_unlock(ip);

    file_t *f = file_alloc();
    if (f == NULL) {
        inode_put(ip);
        return NULL;
    }
    f->ip = ip;
    f->readable = (open_mode & FILE_OPEN_READ) != 0;
    f->writbale = (open_mode & FILE_OPEN_WRITE) != 0;
    f->offset = 0;
    return f;
}

// 减少 file 引用计数；归零时清空槽位并释放关联 inode
void file_close(file_t *file)
{
    if (file == NULL)
        return;

    spinlock_acquire(&lk_file_table);
    assert(file->ref > 0, "file_close: ref == 0");
    file->ref--;
    if (file->ref > 0) {
        spinlock_release(&lk_file_table);
        return;
    }
    inode_t *ip = file->ip;
    file->ip = NULL;
    file->readable = false;
    file->writbale = false;
    file->offset = 0;
    spinlock_release(&lk_file_table);

    if (ip != NULL)
        inode_put(ip);
}

// 按文件类型分发读取操作并推进数据文件偏移量，返回实际读取字节数
uint32 file_read(file_t *file, uint32 len, uint64 dst, bool is_user_dst)
{
    if (file == NULL || !file->readable || file->ip == NULL)
        return 0;

    inode_t *ip = file->ip;
    inode_lock(ip);
    uint16 type = (uint16)ip->disk_info.type;
    uint16 major = (uint16)ip->disk_info.major;
    if (type == INODE_TYPE_DIVICE) {
        // 读取设备前先释放 inode 睡眠锁，避免阻塞式 stdin 长期持锁
        inode_unlock(ip);
        return device_read_data(major, len, dst, is_user_dst);
    }

    uint32 n = 0;
    if (type == INODE_TYPE_DATA) {
        n = inode_read_data(ip, file->offset, len, (void *)dst, is_user_dst);
        file->offset += n;
    } else if (type == INODE_TYPE_DIR) {
        n = dentry_transmit(ip, dst, len, is_user_dst);
    }
    inode_unlock(ip);
    return n;
}

// 按文件类型分发写入操作并推进数据文件偏移量，返回实际写入字节数
uint32 file_write(file_t *file, uint32 len, uint64 src, bool is_user_src)
{
    if (file == NULL || !file->writbale || file->ip == NULL)
        return 0;

    inode_t *ip = file->ip;
    inode_lock(ip);
    uint16 type = (uint16)ip->disk_info.type;
    uint16 major = (uint16)ip->disk_info.major;
    if (type == INODE_TYPE_DIVICE) {
        inode_unlock(ip);
        return device_write_data(major, len, src, is_user_src);
    }

    uint32 n = 0;
    if (type == INODE_TYPE_DATA) {
        n = inode_write_data(ip, file->offset, len, (void *)src, is_user_src);
        file->offset += n;
    }
    inode_unlock(ip);
    return n;
}

// 调整普通数据文件的读写偏移（越界钳制到 [0, size]），失败返回 (uint32)-1
uint32 file_lseek(file_t *file, uint32 lseek_offset, uint32 lseek_flag)
{
    if (file == NULL || file->ip == NULL)
        return (uint32)-1;

    inode_lock(file->ip);
    if (file->ip->disk_info.type != INODE_TYPE_DATA) {
        inode_unlock(file->ip);
        return (uint32)-1;
    }
    uint32 size = file->ip->disk_info.size;
    inode_unlock(file->ip);

    uint32 new_off = file->offset;
    switch (lseek_flag) {
    case FILE_LSEEK_SET:
        new_off = lseek_offset > size ? size : lseek_offset;
        break;
    case FILE_LSEEK_ADD:
        if (file->offset >= size || lseek_offset > size - file->offset)
            new_off = size;
        else
            new_off = file->offset + lseek_offset;
        break;
    case FILE_LSEEK_SUB:
        if (lseek_offset > file->offset)
            new_off = 0;
        else
            new_off = file->offset - lseek_offset;
        break;
    default:
        return (uint32)-1;
    }

    file->offset = new_off;
    return new_off;
}

// 在 lk_file_table 保护下递增 file 引用计数
file_t *file_dup(file_t *file)
{
    assert(file != NULL, "file_dup: NULL file");
    spinlock_acquire(&lk_file_table);
    assert(file->ref > 0, "file_dup: ref == 0");
    file->ref++;
    spinlock_release(&lk_file_table);
    return file;
}

// 填充 file_stat_t 并拷贝至用户空间，成功返回 0，失败返回 (uint32)-1
uint32 file_get_stat(file_t *file, uint64 user_dst)
{
    if (file == NULL || file->ip == NULL)
        return (uint32)-1;

    file_stat_t st;
    inode_lock(file->ip);
    st.type = (uint16)file->ip->disk_info.type;
    st.nlink = (uint16)file->ip->disk_info.nlink;
    st.size = file->ip->disk_info.size;
    st.inode_num = file->ip->inode_num;
    st.offset = file->offset;
    inode_unlock(file->ip);

    return uvm_copyout(myproc()->pgtbl, user_dst, (uint64)&st, sizeof(st)) ? (uint32)-1 : 0;
}
#endif

// 打印超级块描述的磁盘布局信息
static void sb_print(void)
{
    printf("\ndisk layout information:\n");
    printf("1. super block:  block[0]\n");
    printf("2. inode bitmap: block[%d - %d]\n", sb.inode_bitmap_firstblock,
        sb.inode_bitmap_firstblock + sb.inode_bitmap_blocks - 1);
    printf("3. inode region: block[%d - %d]\n", sb.inode_firstblock,
        sb.inode_firstblock + sb.inode_blocks - 1);
    printf("4. data bitmap:  block[%d - %d]\n", sb.data_bitmap_firstblock,
        sb.data_bitmap_firstblock + sb.data_bitmap_blocks - 1);
    printf("5. data region:  block[%d - %d]\n", sb.data_firstblock,
        sb.data_firstblock + sb.data_blocks - 1);
    printf("block size = %d Byte, total size = %d MB, total inode = %d\n\n", sb.block_size,
        (int)((unsigned long long)(sb.total_blocks) * sb.block_size / 1024 / 1024), sb.total_inodes);
}

// 初始化块缓存、超级块、inode 缓存、打开文件表与设备节点
void fs_init(void)
{
    buffer_init();

    buffer_t *buf = buffer_get(FS_SB_BLOCK);
    memmove(&sb, buf->data, sizeof(sb));
    buffer_put(buf);

    assert(sb.magic_num == FS_MAGIC, "fs_init: invalid superblock magic");
    assert(sb.block_size == BLOCK_SIZE, "fs_init: invalid block size");
    sb_print();

#if LAB8
    inode_init();
#endif
#if LAB9
    file_init();
    device_init();
#endif
}
#endif
