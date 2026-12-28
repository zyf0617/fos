#include "mod.h"
#include "../trap/mod.h"

#if LAB6
static uint64 sys_fork(void) { return proc_fork(); }
static uint64 sys_exit(void) { proc_exit(arg_raw(0)); }
static uint64 sys_wait(void) { return proc_wait(arg_raw(0)); }
#if !LAB6
static uint64 sys_yield(void) { proc_yield(); return 0; }
#endif
static uint64 sys_getpid(void) { return myproc()->pid; }
#endif



#if LAB6
static uint64 sys_print_int(void) { printf("%d", (int)arg_raw(0)); return 0; }
static uint64 sys_sleep(void) { timer_wait(arg_raw(0)); return 0; }
#endif

static uint64 (*const services[])(void) = {
#if LAB6
    [SYS_brk] = sys_brk,
    [SYS_mmap] = sys_mmap,
    [SYS_munmap] = sys_munmap,
    [SYS_print_str] = sys_printf,
    [SYS_print_int] = sys_print_int,
    [SYS_getpid] = sys_getpid,
    [SYS_fork] = sys_fork,
    [SYS_wait] = sys_wait,
    [SYS_exit] = sys_exit,
    [SYS_sleep] = sys_sleep,
#if LAB7
    [SYS_alloc_block] = sys_alloc_block,
    [SYS_free_block] = sys_free_block,
    [SYS_alloc_inode] = sys_alloc_inode,
    [SYS_free_inode] = sys_free_inode,
    [SYS_show_bitmap] = sys_show_bitmap,
    [SYS_get_block] = sys_get_block,
    [SYS_read_block] = sys_read_block,
    [SYS_write_block] = sys_write_block,
    [SYS_put_block] = sys_put_block,
    [SYS_show_buffer] = sys_show_buffer,
    [SYS_flush_buffer] = sys_flush_buffer,
#endif
#else
    [SYS_helloworld] = sys_helloworld,
    [SYS_copyin] = sys_copyin,
    [SYS_copyout] = sys_copyout,
    [SYS_copyinstr] = sys_copyinstr,
    [SYS_brk] = sys_brk,
    [SYS_mmap] = sys_mmap,
    [SYS_munmap] = sys_munmap,
    [SYS_printf] = sys_printf,
#endif
};

void syscall(void)
{
    proc_t *p = myproc();
    assert(p && p->tf, "syscall: no trapframe");
    uint64 number = p->tf->a7;
#ifdef LAB6_TESTING
    if (number == 200) {
        p->tf->a0 = proc_test_command(arg_raw(0), arg_raw(1));
        return;
    }
#endif
    p->tf->a0 = number < sizeof(services) / sizeof(services[0]) && services[number]
                ? services[number]() : (uint64)-1;
}

uint64 arg_raw(int index)
{
    proc_t *p = myproc();
    assert(p && p->tf, "arg_raw: no trapframe");
    switch (index)
    {
    case 0: return p->tf->a0;
    case 1: return p->tf->a1;
    case 2: return p->tf->a2;
    case 3: return p->tf->a3;
    case 4: return p->tf->a4;
    case 5: return p->tf->a5;
    default: panic("arg_raw: illegal argument index");
    }
    __builtin_unreachable();
}

void arg_uint32(int index, uint32 *value)
{
    assert(value != NULL, "arg_uint32: NULL output");
    *value = arg_raw(index);
}
void arg_uint64(int index, uint64 *value)
{
    assert(value != NULL, "arg_uint64: NULL output");
    *value = arg_raw(index);
}
int arg_str(int index, char *buffer, int maxlen)
{
    assert(buffer != NULL, "arg_str: NULL output");
    if (maxlen <= 0) return -1;
    return uvm_copyin_str(myproc()->pgtbl, (uint64)buffer, arg_raw(index), maxlen);
}
