#include "mod.h"
#include "../proc/mod.h"

#define BACKSPACE 0x100
#define Ctrl(x) ((x) - '@')

static console_t cons;

// 初始化行缓冲控制台锁与读写/编辑游标
void cons_init(void)
{
    spinlock_init(&cons.lk, "console");
    cons.read_idx = 0;
    cons.writ_idx = 0;
    cons.edit_idx = 0;
}

// 向 UART 同步输出单个字符（处理退格回显擦除）
static void cons_putc(int c)
{
    if (c == BACKSPACE) {
        uart_putc_sync('\b');
        uart_putc_sync(' ');
        uart_putc_sync('\b');
    } else {
        uart_putc_sync(c);
    }
}

// 将内核或用户数据按块输出到串口，返回实际写入字节数
uint32 cons_write(uint32 len, uint64 src, bool is_user_src)
{
    char tmp[64];
    uint32 write_len = 0;
    proc_t *p = myproc();

    while (write_len < len) {
        uint32 cut_len = MIN(len - write_len, (uint32)sizeof(tmp));
        if (is_user_src) {
            if (uvm_copyin(p->pgtbl, (uint64)tmp, src, cut_len))
                break;
        } else {
            memmove(tmp, (const void *)src, cut_len);
        }

        spinlock_acquire(&cons.lk);
        for (uint32 i = 0; i < cut_len; i++)
            cons_putc((unsigned char)tmp[i]);
        spinlock_release(&cons.lk);

        src += cut_len;
        write_len += cut_len;
    }

    return write_len;
}

// 阻塞式行缓冲读取（LAB6=0 时为空实现），遇换行符提前返回
uint32 cons_read(uint32 len, uint64 dst, bool is_user_dst)
{
#if LAB6
    uint32 read_len = 0;
    proc_t *p = myproc();

    while (read_len < len) {
        spinlock_acquire(&cons.lk);
        while (cons.read_idx == cons.writ_idx)
            proc_sleep(&cons.read_idx, &cons.lk);

        char c = cons.buf[cons.read_idx++ % CONSOLE_INPUT_BUF];
        spinlock_release(&cons.lk);

        if (is_user_dst) {
            if (uvm_copyout(p->pgtbl, dst, (uint64)&c, 1))
                break;
        } else {
            memmove((void *)dst, &c, 1);
        }

        dst++;
        read_len++;

        if (c == '\n')
            break;
    }

    return read_len;
#else
    (void)len;
    (void)dst;
    (void)is_user_dst;
    return 0;
#endif
}

// 在串口中断中处理行编辑（Ctrl-U 删行、退格、回车唤醒等待读者）
void cons_edit(int c)
{
    spinlock_acquire(&cons.lk);

    switch (c) {
    case Ctrl('U'):
        while (cons.edit_idx != cons.writ_idx &&
               cons.buf[(cons.edit_idx - 1) % CONSOLE_INPUT_BUF] != '\n') {
            cons.edit_idx--;
            cons_putc(BACKSPACE);
        }
        break;

    case Ctrl('H'):
    case '\x7f':
        if (cons.edit_idx != cons.writ_idx) {
            cons.edit_idx--;
            cons_putc(BACKSPACE);
        }
        break;

    default:
        if (c != 0 && cons.edit_idx - cons.read_idx < CONSOLE_INPUT_BUF) {
            if (c == '\r')
                c = '\n';

            cons_putc(c);
            cons.buf[cons.edit_idx++ % CONSOLE_INPUT_BUF] = (char)c;

            if (c == '\n' || cons.edit_idx == cons.read_idx + CONSOLE_INPUT_BUF) {
                cons.writ_idx = cons.edit_idx;
#if LAB6
                proc_wakeup(&cons.read_idx);
#endif
            }
        }
        break;
    }

    spinlock_release(&cons.lk);
}
