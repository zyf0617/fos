#include "mod.h"
#include "../lib/mod.h"

#if LAB7
extern super_block_t sb;

// 在单个位图块前 valid_count 位中查找首个空闲位并置 1，满则返回 (uint32)-1
static uint32 bitmap_search_and_set(uint32 bitmap_block_num, uint32 valid_count)
{
    buffer_t *buf = buffer_get(bitmap_block_num);
    uint32 nbytes = (valid_count + BIT_PER_BYTE - 1) / BIT_PER_BYTE;

    for (uint32 byte = 0; byte < nbytes; byte++) {
        if (buf->data[byte] == 0xFF)
            continue;
        for (uint32 shift = 0; shift < BIT_PER_BYTE; shift++) {
            uint32 idx = byte * BIT_PER_BYTE + shift;
            if (idx >= valid_count) {
                buffer_put(buf);
                return (uint32)-1;
            }
            uint8 mask = (uint8)(1U << shift);
            if ((buf->data[byte] & mask) == 0) {
                buf->data[byte] |= mask;
                buffer_write(buf);
                buffer_put(buf);
                return idx;
            }
        }
    }

    buffer_put(buf);
    return (uint32)-1;
}

// 将指定位图块的第 index 位清零
static void bitmap_clear(uint32 bitmap_block_num, uint32 index)
{
    assert(index < BIT_PER_BLOCK, "bitmap_clear: index out of range");
    uint32 byte = index / BIT_PER_BYTE;
    uint32 shift = index % BIT_PER_BYTE;
    uint8 mask = (uint8)(1U << shift);

    buffer_t *buf = buffer_get(bitmap_block_num);
    assert((buf->data[byte] & mask) != 0, "bitmap_clear: bit already free");
    buf->data[byte] &= (uint8)(~mask);
    buffer_write(buf);
    buffer_put(buf);
}

// 在数据位图中分配一个空闲数据块，返回全局块号
uint32 bitmap_alloc_block(void)
{
    uint32 current_bit = 0;

    for (uint32 block = 0; block < sb.data_bitmap_blocks; block++) {
        uint32 valid = BIT_PER_BLOCK;
        if (current_bit + BIT_PER_BLOCK > sb.data_blocks)
            valid = sb.data_blocks - current_bit;
        uint32 idx = bitmap_search_and_set(sb.data_bitmap_firstblock + block, valid);
        if (idx != (uint32)-1)
            return sb.data_firstblock + current_bit + idx;
        current_bit += valid;
    }

    panic("bitmap_alloc_block: out of data blocks");
    __builtin_unreachable();
}

// 在 inode 位图中分配一个空闲索引节点，返回 inode 编号
uint32 bitmap_alloc_inode(void)
{
    uint32 current_bit = 0;

    for (uint32 block = 0; block < sb.inode_bitmap_blocks; block++) {
        uint32 valid = BIT_PER_BLOCK;
        if (current_bit + BIT_PER_BLOCK > sb.total_inodes)
            valid = sb.total_inodes - current_bit;
        uint32 idx = bitmap_search_and_set(sb.inode_bitmap_firstblock + block, valid);
        if (idx != (uint32)-1)
            return current_bit + idx;
        current_bit += valid;
    }

    panic("bitmap_alloc_inode: out of inodes");
    __builtin_unreachable();
}

// 释放指定全局块号对应的数据位图位
void bitmap_free_block(uint32 block_num)
{
    assert(block_num >= sb.data_firstblock &&
           block_num < sb.data_firstblock + sb.data_blocks,
           "bitmap_free_block: block_num out of range");
    uint32 rel = block_num - sb.data_firstblock;
    bitmap_clear(sb.data_bitmap_firstblock + rel / BIT_PER_BLOCK, rel % BIT_PER_BLOCK);
}

// 释放指定编号对应的 inode 位图位
void bitmap_free_inode(uint32 inode_num)
{
    assert(inode_num < sb.total_inodes, "bitmap_free_inode: inode_num out of range");
    bitmap_clear(sb.inode_bitmap_firstblock + inode_num / BIT_PER_BLOCK, inode_num % BIT_PER_BLOCK);
}

/* 打印某个bitmap中所有分配出去的bit */
void bitmap_print(bool print_data_bitmap)
{
    uint32 first_block, bitmap_blocks, total_bits;
    uint32 global_base, current_bit = 0;

    if (print_data_bitmap) {
        printf("data bitmap alloced bits:\n");
        first_block = sb.data_bitmap_firstblock;
        bitmap_blocks = sb.data_bitmap_blocks;
        total_bits = sb.data_blocks;
        global_base = sb.data_firstblock;
    } else {
        printf("inode bitmap alloced bits:\n");
        first_block = sb.inode_bitmap_firstblock;
        bitmap_blocks = sb.inode_bitmap_blocks;
        total_bits = sb.total_inodes;
        global_base = 0;
    }

    for (uint32 block = 0; block < bitmap_blocks; block++)
    {
        uint32 bitmap_block_num = first_block + block;
        uint32 bits_in_this_block = BIT_PER_BLOCK;

        if (current_bit + BIT_PER_BLOCK > total_bits)
            bits_in_this_block = total_bits - current_bit;

        buffer_t *buf = buffer_get(bitmap_block_num);
        uint32 nbytes = (bits_in_this_block + BIT_PER_BYTE - 1) / BIT_PER_BYTE;

        for (uint32 byte = 0; byte < nbytes; byte++)
        {
            if (buf->data[byte] == 0) {
                current_bit += BIT_PER_BYTE;
                continue;
            }
            for (uint32 shift = 0; shift < BIT_PER_BYTE; shift++)
            {
                if (current_bit >= total_bits)
                    break;

                uint8 mask = (uint8)(1U << shift);
                if (buf->data[byte] & mask)
                    printf("%d ", global_base + current_bit);
                current_bit++;
            }
        }
        buffer_put(buf);
    }
    printf("over!\n\n");
}
#endif
