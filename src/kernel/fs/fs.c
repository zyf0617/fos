#include "mod.h"
#include "../lib/mod.h"

#if LAB7
super_block_t sb; /* 超级块 */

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

// 初始化块缓存并读取校验超级块（需在进程上下文中调用，以便睡眠等待磁盘中断）
void fs_init(void)
{
    buffer_init();

    buffer_t *buf = buffer_get(FS_SB_BLOCK);
    memmove(&sb, buf->data, sizeof(sb));
    buffer_put(buf);

    assert(sb.magic_num == FS_MAGIC, "fs_init: invalid superblock magic");
    assert(sb.block_size == BLOCK_SIZE, "fs_init: invalid block size");
    sb_print();
}
#endif
