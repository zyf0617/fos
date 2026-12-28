#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <assert.h>
#include "mkfs.h"

static int disk_fd;      // 磁盘映像的文件描述符
static super_block_t sb; // 超级块

unsigned short xshort(unsigned short x)
{
    unsigned short y;
    unsigned char *a = (unsigned char *)&y;
    a[0] = x;
    a[1] = x >> 8;
    return y;
}

unsigned int xint(unsigned int x)
{
    unsigned int y;
    unsigned char *a = (unsigned char *)&y;
    a[0] = x;
    a[1] = x >> 8;
    a[2] = x >> 16;
    a[3] = x >> 24;
    return y;
}

void block_write(unsigned int block_num, void *buf)
{
    off_t offset = (off_t)BLOCK_SIZE * (off_t)block_num;
    if (lseek(disk_fd, offset, SEEK_SET) != offset) {
        perror("lseek");
        exit(1);
    }
    if (write(disk_fd, buf, BLOCK_SIZE) != BLOCK_SIZE) {
        perror("write");
        exit(1);
    }
}

void block_read(unsigned int block_num, void *buf)
{
    off_t offset = (off_t)BLOCK_SIZE * (off_t)block_num;
    if (lseek(disk_fd, offset, SEEK_SET) != offset) {
        perror("lseek");
        exit(1);
    }
    if (read(disk_fd, buf, BLOCK_SIZE) != BLOCK_SIZE) {
        perror("read");
        exit(1);
    }
}

int main(int argc, char *argv[])
{
    assert(argc >= 2);
    assert(BLOCK_SIZE % sizeof(inode_disk_t) == 0);

    unsigned int inode_bitmap_blocks = COUNT_BLOCKS(N_INODE, BIT_PER_BLOCK);
    unsigned int inode_blocks = COUNT_BLOCKS(N_INODE, INODE_PER_BLOCK);
    unsigned int data_bitmap_blocks = COUNT_BLOCKS(N_DATA_BLOCK, BIT_PER_BLOCK);
    unsigned int inode_firstblock = 1 + inode_bitmap_blocks;
    unsigned int data_bitmap_firstblock = inode_firstblock + inode_blocks;
    unsigned int data_firstblock = data_bitmap_firstblock + data_bitmap_blocks;
    unsigned int total_blocks = 1 + inode_bitmap_blocks + inode_blocks
                                + data_bitmap_blocks + N_DATA_BLOCK;

    sb.magic_num = xint(FS_MAGIC);
    sb.block_size = xint(BLOCK_SIZE);
    sb.inode_bitmap_firstblock = xint(1);
    sb.inode_bitmap_blocks = xint(inode_bitmap_blocks);
    sb.inode_firstblock = xint(inode_firstblock);
    sb.inode_blocks = xint(inode_blocks);
    sb.data_bitmap_firstblock = xint(data_bitmap_firstblock);
    sb.data_bitmap_blocks = xint(data_bitmap_blocks);
    sb.data_firstblock = xint(data_firstblock);
    sb.data_blocks = xint(N_DATA_BLOCK);
    sb.total_inodes = xint(N_INODE);
    sb.total_blocks = xint(total_blocks);

    disk_fd = open(argv[1], O_RDWR | O_CREAT | O_TRUNC, 0666);
    if (disk_fd < 0) {
        perror(argv[1]);
        exit(1);
    }

    // 使用稀疏文件创建 5GB 全零磁盘映像，加快构建并节省磁盘空间
    off_t disk_size = (off_t)total_blocks * (off_t)BLOCK_SIZE;
    if (ftruncate(disk_fd, disk_size) != 0) {
        perror("ftruncate");
        exit(1);
    }

    char buf[BLOCK_SIZE];
    memset(buf, 0, BLOCK_SIZE);
    memmove(buf, &sb, sizeof(sb));
    block_write(0, buf);

    close(disk_fd);
    return 0;
}
