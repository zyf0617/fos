#include "mod.h"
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
    uint64 result = next >= old ? uvm_heap_grow(p->pgtbl, old, delta)
                                : uvm_heap_ungrow(p->pgtbl, old, delta);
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
    return uvm_mmap(arg_raw(0), length / PGSIZE, PTE_R | PTE_W);
}
uint64 sys_munmap(void)
{
    uint64 length = arg_raw(1);
    if (!page_length(length)) return (uint64)-1;
    return uvm_munmap(arg_raw(0), length / PGSIZE);
}

#if LAB7
extern super_block_t sb;

// 分配一个空闲数据块，返回全局块号
uint64 sys_alloc_block(void)
{
    return bitmap_alloc_block();
}

// 释放指定数据块
uint64 sys_free_block(void)
{
    uint32 block_num = 0;
    arg_uint32(0, &block_num);
    bitmap_free_block(block_num);
    return 0;
}

// 分配一个空闲 inode，返回编号
uint64 sys_alloc_inode(void)
{
    return bitmap_alloc_inode();
}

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
uint64 sys_show_buffer(void)
{
    buffer_print_info();
    return 0;
}

// 回收非活跃链表中最多 buffer_count 个缓冲数据页
uint64 sys_flush_buffer(void)
{
    uint32 buffer_count = 0;
    arg_uint32(0, &buffer_count);
    buffer_freemem(buffer_count);
    return 0;
}
#endif
