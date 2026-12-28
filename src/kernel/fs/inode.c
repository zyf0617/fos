#include "mod.h"
#include "../lib/mod.h"
#include "../mem/mod.h"

#if LAB8
extern super_block_t sb;

static inode_t inode_cache[N_INODE];
static spinlock_t lk_inode_cache;

#define ENTRY_PER_BLOCK (BLOCK_SIZE / sizeof(uint32))

// 初始化内存 inode 缓存池与各槽位睡眠锁
void inode_init(void)
{
    spinlock_init(&lk_inode_cache, "inode_cache");
    for (int i = 0; i < N_INODE; i++) {
        memset(&inode_cache[i].disk_info, 0, sizeof(inode_disk_t));
        inode_cache[i].valid_info = false;
        inode_cache[i].inode_num = 0;
        inode_cache[i].ref = 0;
        sleeplock_init(&inode_cache[i].slk, "inode");
    }
}

// 分配一个清零的数据块并写回磁盘（用于间接索引块与目录块）
static uint32 alloc_zero_block(void)
{
    uint32 bno = bitmap_alloc_block();
    buffer_t *buf = buffer_get(bno);
    memset(buf->data, 0, BLOCK_SIZE);
    buffer_write(buf);
    buffer_put(buf);
    return bno;
}

// 递归释放索引树中的块；遇到空槽返回 true 表示到达文件末尾
static bool __free_data_blocks(uint32 block_num, uint32 level)
{
    if (block_num == 0)
        return true;

    if (level == 0) {
        bitmap_free_block(block_num);
        return false;
    }

    buffer_t *buf = buffer_get(block_num);
    uint32 *entries = (uint32 *)buf->data;
    bool meet_empty = false;

    for (uint32 i = 0; i < ENTRY_PER_BLOCK; i++) {
        meet_empty = __free_data_blocks(entries[i], level - 1);
        entries[i] = 0;
        if (meet_empty)
            break;
    }
    buffer_put(buf);

    bitmap_free_block(block_num);
    return meet_empty;
}

// 按直接、一级间接、二级间接顺序释放 inode 占用的全部块
static void free_data_blocks(uint32 *inode_index)
{
    uint32 i;
    bool meet_empty = false;

    for (i = 0; i < INODE_INDEX_1; i++) {
        uint32 bno = inode_index[i];
        inode_index[i] = 0;
        meet_empty = __free_data_blocks(bno, 0);
        if (meet_empty)
            return;
    }

    for (; i < INODE_INDEX_2; i++) {
        uint32 bno = inode_index[i];
        inode_index[i] = 0;
        meet_empty = __free_data_blocks(bno, 1);
        if (meet_empty)
            return;
    }

    for (; i < INODE_INDEX_3; i++) {
        uint32 bno = inode_index[i];
        inode_index[i] = 0;
        meet_empty = __free_data_blocks(bno, 2);
        if (meet_empty)
            return;
    }
}

// 将逻辑块号映射到物理块号；alloc 为 false 时遇空槽返回 0 而不新分配
static uint32 locate_or_add_block_ex(uint32 *inode_index, uint32 logical_block_num, bool alloc, bool *is_new)
{
    if (is_new)
        *is_new = false;

    // 直接映射
    if (logical_block_num < INODE_BLOCK_INDEX_1) {
        if (inode_index[logical_block_num] == 0) {
            if (!alloc)
                return 0;
            inode_index[logical_block_num] = bitmap_alloc_block();
            if (is_new)
                *is_new = true;
        }
        return inode_index[logical_block_num];
    }

    // 一级间接映射
    logical_block_num -= INODE_BLOCK_INDEX_1;
    if (logical_block_num < (INODE_INDEX_2 - INODE_INDEX_1) * ENTRY_PER_BLOCK) {
        uint32 slot = INODE_INDEX_1 + logical_block_num / ENTRY_PER_BLOCK;
        uint32 off = logical_block_num % ENTRY_PER_BLOCK;

        if (inode_index[slot] == 0) {
            if (!alloc)
                return 0;
            inode_index[slot] = alloc_zero_block();
        }

        buffer_t *buf = buffer_get(inode_index[slot]);
        uint32 *entries = (uint32 *)buf->data;
        uint32 bno = entries[off];
        if (bno == 0) {
            if (!alloc) {
                buffer_put(buf);
                return 0;
            }
            bno = bitmap_alloc_block();
            entries[off] = bno;
            buffer_write(buf);
            if (is_new)
                *is_new = true;
        }
        buffer_put(buf);
        return bno;
    }

    // 二级间接映射
    logical_block_num -= (INODE_INDEX_2 - INODE_INDEX_1) * ENTRY_PER_BLOCK;
    if (logical_block_num < (INODE_INDEX_3 - INODE_INDEX_2) * ENTRY_PER_BLOCK * ENTRY_PER_BLOCK) {
        uint32 l2_slot = INODE_INDEX_2 + logical_block_num / (ENTRY_PER_BLOCK * ENTRY_PER_BLOCK);
        uint32 rem = logical_block_num % (ENTRY_PER_BLOCK * ENTRY_PER_BLOCK);
        uint32 l1_off = rem / ENTRY_PER_BLOCK;
        uint32 l0_off = rem % ENTRY_PER_BLOCK;

        if (inode_index[l2_slot] == 0) {
            if (!alloc)
                return 0;
            inode_index[l2_slot] = alloc_zero_block();
        }

        buffer_t *buf2 = buffer_get(inode_index[l2_slot]);
        uint32 *l2_entries = (uint32 *)buf2->data;
        uint32 l1_bno = l2_entries[l1_off];
        if (l1_bno == 0) {
            if (!alloc) {
                buffer_put(buf2);
                return 0;
            }
            l1_bno = alloc_zero_block();
            l2_entries[l1_off] = l1_bno;
            buffer_write(buf2);
        }
        buffer_put(buf2);

        buffer_t *buf1 = buffer_get(l1_bno);
        uint32 *l1_entries = (uint32 *)buf1->data;
        uint32 bno = l1_entries[l0_off];
        if (bno == 0) {
            if (!alloc) {
                buffer_put(buf1);
                return 0;
            }
            bno = bitmap_alloc_block();
            l1_entries[l0_off] = bno;
            buffer_write(buf1);
            if (is_new)
                *is_new = true;
        }
        buffer_put(buf1);
        return bno;
    }

    return (uint32)-1;
}

// 在内存 inode 与磁盘 inode 区域之间同步元数据（调用者需持有 ip->slk）
void inode_rw(inode_t *ip, bool write)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "inode_rw: slk not held");
    assert(ip->inode_num < sb.total_inodes, "inode_rw: invalid inode_num");

    uint32 block_num = sb.inode_firstblock + ip->inode_num / INODE_PER_BLOCK;
    uint32 byte_offset = (ip->inode_num % INODE_PER_BLOCK) * sizeof(inode_disk_t);

    buffer_t *buf = buffer_get(block_num);
    if (write) {
        memmove(buf->data + byte_offset, &ip->disk_info, sizeof(inode_disk_t));
        buffer_write(buf);
    } else {
        memmove(&ip->disk_info, buf->data + byte_offset, sizeof(inode_disk_t));
        ip->valid_info = true;
    }
    buffer_put(buf);
}

// 从 inode 缓存查找或分配槽位并增加引用计数（不加睡眠锁、不读盘）
inode_t *inode_get(uint32 inode_num)
{
    inode_t *empty = NULL;

    spinlock_acquire(&lk_inode_cache);
    for (int i = 0; i < N_INODE; i++) {
        if (inode_cache[i].ref > 0 && inode_cache[i].inode_num == inode_num) {
            inode_cache[i].ref++;
            spinlock_release(&lk_inode_cache);
            return &inode_cache[i];
        }
        if (empty == NULL && inode_cache[i].ref == 0)
            empty = &inode_cache[i];
    }

    if (empty == NULL) {
        spinlock_release(&lk_inode_cache);
        panic("inode_get: no free inode slot");
    }

    empty->inode_num = inode_num;
    empty->ref = 1;
    empty->valid_info = false;
    spinlock_release(&lk_inode_cache);
    return empty;
}

// 分配并初始化新 inode，写回磁盘后返回带引用的指针
inode_t *inode_create(uint16 type, uint16 major, uint16 minor)
{
    uint32 inode_num = bitmap_alloc_inode();
    inode_t *ip = inode_get(inode_num);

    inode_lock(ip);
    memset(&ip->disk_info, 0, sizeof(inode_disk_t));
    ip->disk_info.type = (short)type;
    ip->disk_info.major = (short)major;
    ip->disk_info.minor = (short)minor;
    ip->disk_info.nlink = 1;
    ip->disk_info.size = 0;
    if (type == INODE_TYPE_DIR)
        ip->disk_info.index[0] = alloc_zero_block();
    inode_rw(ip, true);
    ip->valid_info = true;
    inode_unlock(ip);

    return ip;
}

// 增加 inode 引用计数并返回原指针
inode_t *inode_dup(inode_t *ip)
{
    assert(ip != NULL, "inode_dup: NULL ip");
    spinlock_acquire(&lk_inode_cache);
    assert(ip->ref > 0, "inode_dup: ref == 0");
    ip->ref++;
    spinlock_release(&lk_inode_cache);
    return ip;
}

// 获取 inode 睡眠锁，必要时从磁盘加载元数据
void inode_lock(inode_t *ip)
{
    assert(ip != NULL && ip->ref >= 1, "inode_lock: invalid inode");
    sleeplock_acquire(&ip->slk);
    if (!ip->valid_info)
        inode_rw(ip, false);
}

// 释放 inode 睡眠锁（调用者需持有 ip->slk）
void inode_unlock(inode_t *ip)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "inode_unlock: slk not held");
    sleeplock_release(&ip->slk);
}

// 释放 inode 引用；若为最后引用且 nlink 为 0，则回收磁盘块与 inode
void inode_put(inode_t *ip)
{
    if (ip == NULL)
        return;

    spinlock_acquire(&lk_inode_cache);
    if (ip->ref == 1 && ip->valid_info && ip->disk_info.nlink == 0) {
        // 释放 lk_inode_cache 后再加睡眠锁执行删除，期间保持 ref == 1 防止并发回收
        spinlock_release(&lk_inode_cache);
        sleeplock_acquire(&ip->slk);
        inode_delete(ip);
        sleeplock_release(&ip->slk);
        spinlock_acquire(&lk_inode_cache);
    }
    assert(ip->ref > 0, "inode_put: ref == 0");
    ip->ref--;
    if (ip->ref == 0)
        ip->valid_info = false;
    spinlock_release(&lk_inode_cache);
}

// 释放 inode 数据块、清空磁盘记录并归还 inode 位图位（调用者需持有 ip->slk）
void inode_delete(inode_t *ip)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "inode_delete: slk not held");

    free_data_blocks(ip->disk_info.index);
    memset(&ip->disk_info, 0, sizeof(inode_disk_t));
    inode_rw(ip, true);
    bitmap_free_inode(ip->inode_num);
    ip->valid_info = false;
}

// 从 inode 读取数据到内核或用户缓冲区，返回实际读取字节数（调用者需持有 ip->slk）
uint32 inode_read_data(inode_t *ip, uint32 offset, uint32 len, void *dst, bool is_user_dst)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "inode_read_data: slk not held");

    if (offset >= ip->disk_info.size || len == 0)
        return 0;
    if (len > ip->disk_info.size - offset)
        len = ip->disk_info.size - offset;

    uint32 total = 0;
    uint8 *kd = (uint8 *)dst;
    uint64 ud = (uint64)dst;

    while (total < len) {
        uint32 logical_blk = offset / BLOCK_SIZE;
        uint32 blk_off = offset % BLOCK_SIZE;
        uint32 cut = MIN(len - total, BLOCK_SIZE - blk_off);

        uint32 bno = locate_or_add_block_ex(ip->disk_info.index, logical_blk, false, NULL);
        if (bno == (uint32)-1 || bno == 0)
            break;

        buffer_t *buf = buffer_get(bno);
        if (is_user_dst) {
            if (uvm_copyout(myproc()->pgtbl, ud, (uint64)(buf->data + blk_off), cut)) {
                buffer_put(buf);
                break;
            }
            ud += cut;
        } else {
            memmove(kd, buf->data + blk_off, cut);
            kd += cut;
        }
        buffer_put(buf);

        offset += cut;
        total += cut;
    }

    return total;
}

// 将内核或用户数据写入 inode 并更新 size 与磁盘元数据（调用者需持有 ip->slk）
uint32 inode_write_data(inode_t *ip, uint32 offset, uint32 len, void *src, bool is_user_src)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "inode_write_data: slk not held");

    if (len == 0)
        return 0;
    if (offset > INODE_MAX_SIZE - len)
        return 0;
    if (offset > ip->disk_info.size)
        return 0;

    uint32 total = 0;
    const uint8 *ks = (const uint8 *)src;
    uint64 us = (uint64)src;

    while (total < len) {
        uint32 logical_blk = offset / BLOCK_SIZE;
        uint32 blk_off = offset % BLOCK_SIZE;
        uint32 cut = MIN(len - total, BLOCK_SIZE - blk_off);

        bool is_new = false;
        uint32 bno = locate_or_add_block_ex(ip->disk_info.index, logical_blk, true, &is_new);
        if (bno == (uint32)-1)
            break;

        buffer_t *buf = buffer_get(bno);
        if (is_new && cut < BLOCK_SIZE)
            memset(buf->data, 0, BLOCK_SIZE);

        if (is_user_src) {
            if (uvm_copyin(myproc()->pgtbl, (uint64)(buf->data + blk_off), us, cut)) {
                buffer_put(buf);
                break;
            }
            us += cut;
        } else {
            memmove(buf->data + blk_off, ks, cut);
            ks += cut;
        }
        buffer_write(buf);
        buffer_put(buf);

        offset += cut;
        total += cut;
    }

    if (offset > ip->disk_info.size)
        ip->disk_info.size = offset;
    inode_rw(ip, true);

    return total;
}

static char *inode_type_list[] = {"DATA", "DIR", "DEVICE"};

void inode_print(inode_t *ip, char *name)
{
    assert(sleeplock_holding(&ip->slk), "inode_print: slk");

    spinlock_acquire(&lk_inode_cache);

    printf("inode %s:\n", name);
    printf("ref = %d, inode_num = %d, valid_info = %d\n", ip->ref, ip->inode_num, ip->valid_info);
    printf("type = %s, major = %d, minor = %d, nlink = %d, size = %d\n",
        inode_type_list[ip->disk_info.type],
        ip->disk_info.major, ip->disk_info.minor, ip->disk_info.nlink, ip->disk_info.size);

    printf("index_list = [ ");
    for (int i = 0; i < INODE_INDEX_1; i++)
        printf("%d ", ip->disk_info.index[i]);
    printf("] [ ");
    for (int i = INODE_INDEX_1; i < INODE_INDEX_2; i++)
        printf("%d ", ip->disk_info.index[i]);
    printf("] [ ");
    for (int i = INODE_INDEX_2; i < INODE_INDEX_3; i++)
        printf("%d ", ip->disk_info.index[i]);
    printf("]\n\n");

    spinlock_release(&lk_inode_cache);
}
#endif
