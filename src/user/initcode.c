#include "sys.h"

#if LAB9
#ifndef LAB9_TEST_NAME
#define LAB9_TEST_NAME "test_1"
#endif

static int ustrlen(const char *s)
{
    int n = 0;
    while (s[n] != '\0')
        n++;
    return n;
}

__attribute__((section(".text.entry"))) int main(void)
{
    char path[] = "./" LAB9_TEST_NAME;
    char arg0[] = LAB9_TEST_NAME;
    char arg1[] = "111";
    char arg2[] = "222";
    char arg3[] = "333";
    char *argv[] = {arg0, arg1, arg2, arg3, 0};

    char str_1[] = "initcode: fork fail!\n";
    char str_2[] = "\n======== test start  ========\n\n";
    char str_3[] = "\n======== test sucess ========\n";
    char str_4[] = "\n======== test fail   ========\n";
    char str_5[] = "initcode: exec fail!\n";

    long pid = syscall(SYS_fork);

    if (pid < 0) {
        syscall(SYS_write, 1, sizeof(str_1) - 1, str_1);
    } else if (pid == 0) {
        syscall(SYS_write, 1, 4, "run ");
        syscall(SYS_write, 1, ustrlen(path), path);
        for (int i = 0; argv[i] != 0; i++) {
            syscall(SYS_write, 1, 1, " ");
            syscall(SYS_write, 1, ustrlen(argv[i]), argv[i]);
        }
        syscall(SYS_write, 1, 1, "\n");
        syscall(SYS_write, 1, sizeof(str_2) - 1, str_2);
        long ret = syscall(SYS_exec, path, argv);
        if (ret != 0) {
            syscall(SYS_write, 1, sizeof(str_5) - 1, str_5);
            syscall(SYS_exit, 1);
        }
    } else {
        unsigned int exit_state = 1;
        syscall(SYS_wait, &exit_state);
        if (exit_state == 0)
            syscall(SYS_write, 1, sizeof(str_3) - 1, str_3);
        else
            syscall(SYS_write, 1, sizeof(str_4) - 1, str_4);
    }

    for (;;)
        syscall(SYS_sleep, 10);
}
#else
#ifndef LAB4_SCENARIO
#define LAB4_SCENARIO 0
#endif
#ifdef LAB4_TEST
extern long context_probe(void);
static void fail(void)
{
    asm volatile("ld zero, 16(zero)" ::: "memory");
    while (1) ;
}
#endif

__attribute__((section(".text.entry"))) int main(void)
{
#if LAB7
#if LAB4_SCENARIO == 2
    #define NUM 20
    #define N_BUFFER 8
    unsigned int block_num[NUM];
    unsigned int inode_num[NUM];

    for (int i = 0; i < NUM; i++)
        block_num[i] = (unsigned int)syscall(SYS_alloc_block);

    syscall(SYS_flush_buffer, N_BUFFER);
    syscall(SYS_show_bitmap, 0);

    for (int i = 0; i < NUM; i += 2)
        syscall(SYS_free_block, block_num[i]);

    syscall(SYS_flush_buffer, N_BUFFER);
    syscall(SYS_show_bitmap, 0);

    for (int i = 1; i < NUM; i += 2)
        syscall(SYS_free_block, block_num[i]);

    syscall(SYS_flush_buffer, N_BUFFER);
    syscall(SYS_show_bitmap, 0);

    for (int i = 0; i < NUM; i++)
        inode_num[i] = (unsigned int)syscall(SYS_alloc_inode);

    syscall(SYS_flush_buffer, N_BUFFER);
    syscall(SYS_show_bitmap, 1);

    for (int i = 0; i < NUM; i++)
        syscall(SYS_free_inode, inode_num[i]);

    syscall(SYS_flush_buffer, N_BUFFER);
    syscall(SYS_show_bitmap, 1);

    syscall(SYS_print_str, "lab-7 test-2 DONE\n");
    for (;;)
        syscall(SYS_sleep, 10);
#elif LAB4_SCENARIO == 3
    #define PGSIZE 4096
    #define N_BUFFER 8
    #define BLOCK_BASE 5000
    char data[PGSIZE], tmp[PGSIZE];
    unsigned long long buffer[N_BUFFER];

    for (int i = 0; i < 8; i++)
        data[i] = 'A' + i;
    data[8] = '\n';
    data[9] = '\0';

    syscall(SYS_print_str, "\nstate-1 ");
    syscall(SYS_show_buffer);

    buffer[0] = (unsigned long long)syscall(SYS_get_block, BLOCK_BASE);
    syscall(SYS_write_block, buffer[0], data);
    syscall(SYS_put_block, buffer[0]);

    syscall(SYS_print_str, "\nstate-2 ");
    syscall(SYS_show_buffer);

    syscall(SYS_flush_buffer, N_BUFFER);

    buffer[0] = (unsigned long long)syscall(SYS_get_block, BLOCK_BASE);
    syscall(SYS_read_block, buffer[0], tmp);
    syscall(SYS_put_block, buffer[0]);

    syscall(SYS_print_str, "\nwrite data: ");
    syscall(SYS_print_str, data);
    syscall(SYS_print_str, "read data: ");
    syscall(SYS_print_str, tmp);

    syscall(SYS_print_str, "\nstate-3 ");
    syscall(SYS_show_buffer);

    buffer[0] = (unsigned long long)syscall(SYS_get_block, BLOCK_BASE);
    buffer[3] = (unsigned long long)syscall(SYS_get_block, BLOCK_BASE + 3);
    buffer[7] = (unsigned long long)syscall(SYS_get_block, BLOCK_BASE + 7);
    buffer[2] = (unsigned long long)syscall(SYS_get_block, BLOCK_BASE + 2);
    buffer[4] = (unsigned long long)syscall(SYS_get_block, BLOCK_BASE + 4);

    syscall(SYS_print_str, "\nstate-4 ");
    syscall(SYS_show_buffer);

    syscall(SYS_put_block, buffer[7]);
    syscall(SYS_put_block, buffer[0]);
    syscall(SYS_put_block, buffer[4]);

    syscall(SYS_print_str, "\nstate-5 ");
    syscall(SYS_show_buffer);

    syscall(SYS_flush_buffer, 3);

    syscall(SYS_print_str, "\nstate-6 ");
    syscall(SYS_show_buffer);

    syscall(SYS_put_block, buffer[2]);
    syscall(SYS_put_block, buffer[3]);

    syscall(SYS_print_str, "lab-7 test-3 DONE\n");
    for (;;)
        syscall(SYS_sleep, 10);
#else
    syscall(SYS_print_str, "hello, world!\n");
    for (;;)
        syscall(SYS_sleep, 10);
#endif
#elif LAB6
    syscall(SYS_print_str, "lab-6 proczero: hello world!\n");
    long pid = syscall(SYS_fork);
    if (pid == 0) {
        syscall(SYS_print_str, "lab-6 child: sleeping 30 ticks\n");
        syscall(SYS_sleep, 30);
        syscall(SYS_exit, 1234);
    }
    int status = 0;
    if (pid > 0 && syscall(SYS_wait, &status) == pid && status == 1234)
        syscall(SYS_print_str, "lab-6 fork/sleep/wait demo PASS\n");
    else
        syscall(SYS_print_str, "lab-6 demo FAILED\n");
    for (;;) {
        if (syscall(SYS_wait, 0) == -1) syscall(SYS_sleep, 1);
    }
#else
#ifdef LAB4_TEST
    if (syscall(SYS_helloworld) != 0 || syscall(SYS_helloworld) != 0)
        fail();
    if (LAB4_SCENARIO == 1 && syscall(12345) != -1)
        fail();
    if (context_probe() != 0)
        fail();
    syscall(98);
    if (LAB4_SCENARIO == 2)
        asm volatile("ld zero, 0(zero)" ::: "memory");
    if (LAB4_SCENARIO == 3)
        asm volatile("sd zero, 0(%0)" : : "r"(0x1000ul) : "memory");
    if (LAB4_SCENARIO == 4)
        asm volatile("ld zero, 0(%0)" : : "r"((1ul << 38) - 8192) : "memory");
    if (LAB4_SCENARIO == 5)
        asm volatile("jalr zero, 0(%0)" : : "r"(0x80200000ul) : "memory");
#else
    syscall(SYS_helloworld);
    syscall(SYS_helloworld);
    int values[5];
    if (syscall(SYS_copyout, values) != 5 || syscall(SYS_copyin, values, 5) != 0)
        goto demo_failed;
    syscall(SYS_copyinstr, "hello, Lab 5");
    unsigned long heap = syscall(SYS_brk, 0);
    if (syscall(SYS_brk, heap + 9 * 4096) != heap + 9 * 4096 ||
        syscall(SYS_brk, heap + 4 * 4096) != heap + 4 * 4096)
        goto demo_failed;
    volatile char large[4 * 4096];
    large[0] = 'a';
    large[sizeof(large) - 1] = 'z';
    if (large[0] != 'a' || large[sizeof(large) - 1] != 'z') goto demo_failed;
    unsigned long area = syscall(SYS_mmap, 0, 3 * 4096);
    if (!area) goto demo_failed;
    *(volatile int *)area = 2026;
    if (*(volatile int *)area != 2026 || syscall(SYS_munmap, area, 3 * 4096) != 0)
        goto demo_failed;
    syscall(SYS_printf, "lab-5 demo PASS\n");
    while (1) asm volatile("" ::: "memory");
demo_failed:
    syscall(SYS_printf, "lab-5 demo FAILED\n");
#endif
    while (1)
        asm volatile("" ::: "memory");
#endif
}
#endif
