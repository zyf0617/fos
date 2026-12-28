#include "mod.h"
#include "../lib/mod.h"
#include "../mem/mod.h"

#if LAB7
static buffer_node_t buf_cache[N_BUFFER];
static buffer_node_t buf_head_active, buf_head_inactive;
static spinlock_t lk_buf_cache;

// 将节点从原链表摘除并插入活跃/非活跃链表头部或尾部（调用者需持有 lk_buf_cache）
static void insert_node(buffer_node_t *node, bool insert_active, bool insert_next)
{
    if (node->next != NULL && node->prev != NULL) {
        node->next->prev = node->prev;
        node->prev->next = node->next;
    }

    buffer_node_t *head = insert_active ? &buf_head_active : &buf_head_inactive;

    if (insert_next) {
        node->next = head->next;
        node->next->prev = node;
        node->prev = head;
        head->next = node;
    } else {
        node->prev = head->prev;
        node->prev->next = node;
        node->next = head;
        head->prev = node;
    }
}

// 块设备读写分发：VF2 使用 SDIO，QEMU 使用 virtio-blk
static void disk_rw(buffer_t *buf, bool write)
{
#ifdef VISIONFIVE2
    sdio_disk_rw(buf, write);
#else
    virtio_disk_rw(buf, write);
#endif
}

// 初始化缓冲缓存池与活跃/非活跃双向循环链表
void buffer_init(void)
{
    spinlock_init(&lk_buf_cache, "buf_cache");

    buf_head_active.next = &buf_head_active;
    buf_head_active.prev = &buf_head_active;
    buf_head_inactive.next = &buf_head_inactive;
    buf_head_inactive.prev = &buf_head_inactive;

    for (uint32 i = 0; i < N_BUFFER; i++) {
        buffer_node_t *node = &buf_cache[i];
        node->buf.block_num = BLOCK_NUM_UNUSED;
        node->buf.ref = 0;
        node->buf.data = NULL;
        node->buf.valid = false;
        node->buf.disk = false;
        sleeplock_init(&node->buf.slk, "buffer");
        node->next = NULL;
        node->prev = NULL;
        insert_node(node, false, false);
    }
}

// 从磁盘读入块数据到缓冲区（调用者需持有 buf->slk）
static void buffer_read(buffer_t *buf)
{
    assert(sleeplock_holding(&buf->slk), "buffer_read: slk not held");
    assert(buf->data != NULL, "buffer_read: NULL data");
    disk_rw(buf, false);
}

// 将缓冲区数据写回磁盘并标记为有效（调用者需持有 buf->slk）
void buffer_write(buffer_t *buf)
{
    assert(sleeplock_holding(&buf->slk), "buffer_write: slk not held");
    assert(buf->data != NULL, "buffer_write: NULL data");
    disk_rw(buf, true);
    buf->valid = true;
}

// 获取指定块号对应的缓冲区并加睡眠锁，未命中时按 LRU 淘汰最不活跃节点
buffer_t *buffer_get(uint32 block_num)
{
    buffer_node_t *node = NULL;

    spinlock_acquire(&lk_buf_cache);

    // 1. 在活跃链表中查找
    for (node = buf_head_active.next; node != &buf_head_active; node = node->next) {
        if (node->buf.block_num == block_num) {
            node->buf.ref++;
            insert_node(node, true, true);
            spinlock_release(&lk_buf_cache);
            sleeplock_acquire(&node->buf.slk);
            if (!node->buf.valid) {
                if (node->buf.data == NULL) {
                    node->buf.data = pmem_alloc(false);
                    assert(node->buf.data != NULL, "buffer_get: out of memory");
                }
                buffer_read(&node->buf);
                node->buf.valid = true;
            }
            return &node->buf;
        }
    }

    // 2. 在非活跃链表中查找
    for (node = buf_head_inactive.next; node != &buf_head_inactive; node = node->next) {
        if (node->buf.block_num == block_num) {
            node->buf.ref++;
            insert_node(node, true, true);
            spinlock_release(&lk_buf_cache);
            sleeplock_acquire(&node->buf.slk);
            if (!node->buf.valid) {
                if (node->buf.data == NULL) {
                    node->buf.data = pmem_alloc(false);
                    assert(node->buf.data != NULL, "buffer_get: out of memory");
                }
                buffer_read(&node->buf);
                node->buf.valid = true;
            }
            return &node->buf;
        }
    }

    // 3. 缓存未命中：淘汰最不活跃节点并移至活跃链表尾部
    if (buf_head_inactive.prev == &buf_head_inactive) {
        spinlock_release(&lk_buf_cache);
        panic("buffer_get: no inactive buffer available");
    }

    node = buf_head_inactive.prev;
    node->buf.block_num = block_num;
    node->buf.ref = 1;
    node->buf.valid = false;
    insert_node(node, true, false);
    spinlock_release(&lk_buf_cache);

    sleeplock_acquire(&node->buf.slk);
    if (!node->buf.valid) {
        if (node->buf.data == NULL) {
            node->buf.data = pmem_alloc(false);
            assert(node->buf.data != NULL, "buffer_get: out of memory");
        }
        buffer_read(&node->buf);
        node->buf.valid = true;
    }
    return &node->buf;
}

// 释放缓冲区睡眠锁与引用；引用归零时移至非活跃链表头部
void buffer_put(buffer_t *buf)
{
    assert(buf != NULL, "buffer_put: NULL buf");
    assert(sleeplock_holding(&buf->slk), "buffer_put: slk not held");
    sleeplock_release(&buf->slk);

    buffer_node_t *node = (buffer_node_t *)buf;
    spinlock_acquire(&lk_buf_cache);
    assert(node->buf.ref > 0, "buffer_put: ref already 0");
    node->buf.ref--;
    if (node->buf.ref == 0) {
        insert_node(node, false, true);
    }
    spinlock_release(&lk_buf_cache);
}

// 从非活跃链表尾部起回收最多 buffer_count 个缓冲数据页，返回实际释放页数
uint32 buffer_freemem(uint32 buffer_count)
{
    uint32 freed = 0;

    spinlock_acquire(&lk_buf_cache);
    for (buffer_node_t *node = buf_head_inactive.prev;
         node != &buf_head_inactive && freed < buffer_count;
         node = node->prev) {
        if (node->buf.data != NULL) {
            pmem_free((uint64)node->buf.data, false);
            node->buf.data = NULL;
            node->buf.block_num = BLOCK_NUM_UNUSED;
            node->buf.valid = false;
            freed++;
        }
    }
    spinlock_release(&lk_buf_cache);

    return freed;
}

/* 输出buffer_cache的信息 (for test) */
void buffer_print_info(void)
{
    buffer_node_t *node;

    assert(N_BUFFER == N_BUFFER_TEST, "buffer_print_info: invalid N_BUFFER");

    spinlock_acquire(&lk_buf_cache);

    printf("buffer_cache information:\n");

    printf("1.active list:\n");
    for (node = buf_head_active.next; node != &buf_head_active; node = node->next) {
        printf("buffer %d(ref = %d): page(pa = %p) -> block[%d]\n",
            (int)(node - buf_cache), node->buf.ref, (uint64)node->buf.data, node->buf.block_num);
    }
    printf("over!\n");

    printf("2.inactive list:\n");
    for (node = buf_head_inactive.next; node != &buf_head_inactive; node = node->next) {
        printf("buffer %d(ref = %d): page(pa = %p) -> block[%d]\n",
            (int)(node - buf_cache), node->buf.ref, (uint64)node->buf.data, node->buf.block_num);
    }
    printf("over!\n");

    spinlock_release(&lk_buf_cache);
}
#endif
