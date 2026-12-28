#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <assert.h>
#include "mkfs.h"

static int disk_fd;
static super_block_t sb;
static unsigned int global_inode_num = 0;
static unsigned int global_block_num = 0;

static char bitmap_buf[BLOCK_SIZE];
static char inode_buf[BLOCK_SIZE];
static char data_buf[BLOCK_SIZE];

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

void block_rw(unsigned int block_num, void *buf, bool write_it)
{
    off_t offset = (off_t)BLOCK_SIZE * (off_t)block_num;
    if (lseek(disk_fd, offset, SEEK_SET) != offset) {
        perror("lseek");
        exit(1);
    }

    if (write_it) {
        if (write(disk_fd, buf, BLOCK_SIZE) != BLOCK_SIZE) {
            perror("write");
            exit(1);
        }
    } else {
        if (read(disk_fd, buf, BLOCK_SIZE) != BLOCK_SIZE) {
            perror("read");
            exit(1);
        }
    }
}

void inode_rw(unsigned int inode_num, inode_disk_t *ip, bool write_it)
{
    unsigned int block_num = sb.inode_firstblock + inode_num / INODE_PER_BLOCK;
    unsigned int byte_offset = (inode_num % INODE_PER_BLOCK) * sizeof(inode_disk_t);

    block_rw(block_num, inode_buf, false);
    if (write_it) {
        memcpy(inode_buf + byte_offset, ip, sizeof(inode_disk_t));
        block_rw(block_num, inode_buf, true);
    } else {
        memcpy(ip, inode_buf + byte_offset, sizeof(inode_disk_t));
    }
}

unsigned int block_alloc(void)
{
    unsigned int block_num = sb.data_bitmap_firstblock + global_block_num / BIT_PER_BLOCK;
    unsigned int bit_offset = global_block_num % BIT_PER_BLOCK;
    unsigned int byte_offset = bit_offset / BIT_PER_BYTE;
    bit_offset = bit_offset % BIT_PER_BYTE;

    block_rw(block_num, bitmap_buf, false);
    bitmap_buf[byte_offset] |= (1U << bit_offset);
    block_rw(block_num, bitmap_buf, true);

    return sb.data_firstblock + global_block_num++;
}

unsigned int inode_alloc(void)
{
    unsigned int block_num = sb.inode_bitmap_firstblock + global_inode_num / BIT_PER_BLOCK;
    unsigned int bit_offset = global_inode_num % BIT_PER_BLOCK;
    unsigned int byte_offset = bit_offset / BIT_PER_BYTE;
    bit_offset = bit_offset % BIT_PER_BYTE;

    block_rw(block_num, bitmap_buf, false);
    bitmap_buf[byte_offset] |= (1U << bit_offset);
    block_rw(block_num, bitmap_buf, true);

    return global_inode_num++;
}

void inode_init(inode_disk_t *ip, short type, short major, short minor)
{
    memset(ip, 0, sizeof(*ip));
    ip->type = type;
    ip->major = major;
    ip->minor = minor;
    ip->nlink = 1;
}

void inode_append(inode_disk_t *ip, void *data, unsigned int len)
{
    if (len == 0)
        return;

    unsigned int old_blocks = COUNT_BLOCKS(ip->size, BLOCK_SIZE);
    unsigned int new_blocks = COUNT_BLOCKS(ip->size + len, BLOCK_SIZE);
    unsigned int tmp = ip->size / BLOCK_SIZE;
    unsigned int tar_len = len;
    char *data_new = (char *)data;

    if (new_blocks > old_blocks) {
        if (new_blocks > INODE_BLOCK_INDEX_1) {
            fprintf(stderr, "inode_append: data len out of space!\n");
            exit(1);
        }
        for (unsigned int i = old_blocks; i < new_blocks; i++)
            ip->index[i] = block_alloc();
    }

    while (len > 0) {
        unsigned int cut_len;
        if (tmp == ip->size / BLOCK_SIZE && (ip->size % BLOCK_SIZE) != 0) {
            cut_len = MIN(BLOCK_SIZE - (ip->size % BLOCK_SIZE), len);
            unsigned int offset = ip->size % BLOCK_SIZE;
            block_rw(ip->index[tmp], data_buf, false);
            memcpy(data_buf + offset, data_new, cut_len);
        } else {
            cut_len = MIN(BLOCK_SIZE, len);
            memset(data_buf, 0, BLOCK_SIZE);
            memcpy(data_buf, data_new, cut_len);
        }
        block_rw(ip->index[tmp], data_buf, true);

        len -= cut_len;
        data_new += cut_len;
        tmp++;
    }
    ip->size += tar_len;
}

int main(int argc, char *argv[])
{
    assert(argc >= 2);
    assert(BLOCK_SIZE % sizeof(inode_disk_t) == 0);

    inode_disk_t inode[3];
    unsigned int inode_num[3];
    dentry_t dentry[4];
    memset(dentry, 0, sizeof(dentry));

    sb.magic_num = FS_MAGIC;
    sb.block_size = BLOCK_SIZE;
    sb.inode_bitmap_firstblock = 1;
    sb.inode_bitmap_blocks = COUNT_BLOCKS(N_INODE, BIT_PER_BLOCK);
    sb.inode_firstblock = sb.inode_bitmap_firstblock + sb.inode_bitmap_blocks;
    sb.inode_blocks = COUNT_BLOCKS(N_INODE, INODE_PER_BLOCK);
    sb.data_bitmap_firstblock = sb.inode_firstblock + sb.inode_blocks;
    sb.data_bitmap_blocks = COUNT_BLOCKS(N_DATA_BLOCK, BIT_PER_BLOCK);
    sb.data_firstblock = sb.data_bitmap_firstblock + sb.data_bitmap_blocks;
    sb.data_blocks = N_DATA_BLOCK;
    sb.total_inodes = N_INODE;
    sb.total_blocks = 1 + sb.inode_bitmap_blocks + sb.inode_blocks
                      + sb.data_bitmap_blocks + sb.data_blocks;

    disk_fd = open(argv[1], O_RDWR | O_CREAT | O_TRUNC, 0666);
    if (disk_fd < 0) {
        perror(argv[1]);
        exit(1);
    }

    off_t disk_size = (off_t)sb.total_blocks * (off_t)BLOCK_SIZE;
    if (ftruncate(disk_fd, disk_size) != 0) {
        perror("ftruncate");
        exit(1);
    }

    // 根目录
    inode_num[0] = inode_alloc();
    assert(inode_num[0] == ROOT_INODE_NUM);
    inode_init(&inode[0], INODE_TYPE_DIR, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);

    dentry[0].inode_num = xint(inode_num[0]);
    dentry[1].inode_num = xint(inode_num[0]);
    strcpy(dentry[0].name, ".");
    strcpy(dentry[1].name, "..");
    inode_append(&inode[0], dentry, sizeof(dentry_t) * 2);

    // 预置文件：ABCD.txt 与 abcd.txt
    inode_num[1] = inode_alloc();
    inode_num[2] = inode_alloc();
    inode_init(&inode[1], INODE_TYPE_DATA, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);
    inode_init(&inode[2], INODE_TYPE_DATA, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);

    dentry[2].inode_num = xint(inode_num[1]);
    dentry[3].inode_num = xint(inode_num[2]);
    strcpy(dentry[2].name, "ABCD.txt");
    strcpy(dentry[3].name, "abcd.txt");
    inode_append(&inode[0], dentry + 2, sizeof(dentry_t) * 2);

    char tmp[26];
    for (int i = 0; i < 26; i++)
        tmp[i] = 'A' + i;
    for (int i = 0; i < 200; i++)
        inode_append(&inode[1], tmp, sizeof(tmp));
    for (int i = 0; i < 26; i++)
        tmp[i] = 'a' + i;
    for (int i = 0; i < 500; i++)
        inode_append(&inode[2], tmp, sizeof(tmp));

    // 写回超级块与 inode
    super_block_t sb_disk;
    sb_disk.magic_num = xint(sb.magic_num);
    sb_disk.block_size = xint(sb.block_size);
    sb_disk.inode_bitmap_blocks = xint(sb.inode_bitmap_blocks);
    sb_disk.inode_bitmap_firstblock = xint(sb.inode_bitmap_firstblock);
    sb_disk.inode_blocks = xint(sb.inode_blocks);
    sb_disk.inode_firstblock = xint(sb.inode_firstblock);
    sb_disk.data_bitmap_blocks = xint(sb.data_bitmap_blocks);
    sb_disk.data_bitmap_firstblock = xint(sb.data_bitmap_firstblock);
    sb_disk.data_blocks = xint(sb.data_blocks);
    sb_disk.data_firstblock = xint(sb.data_firstblock);
    sb_disk.total_inodes = xint(sb.total_inodes);
    sb_disk.total_blocks = xint(sb.total_blocks);
    memset(data_buf, 0, BLOCK_SIZE);
    memcpy(data_buf, &sb_disk, sizeof(sb_disk));
    block_rw(0, data_buf, true);

    for (int i = 0; i < 3; i++) {
        inode[i].type = xshort(inode[i].type);
        inode[i].major = xshort(inode[i].major);
        inode[i].minor = xshort(inode[i].minor);
        inode[i].nlink = xshort(inode[i].nlink);
        inode[i].size = xint(inode[i].size);
        for (int j = 0; j < INODE_INDEX_3; j++)
            inode[i].index[j] = xint(inode[i].index[j]);
        inode_rw(inode_num[i], &inode[i], true);
    }

    close(disk_fd);
    return 0;
}
