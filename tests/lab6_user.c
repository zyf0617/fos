#include "../src/user/sys.h"
#define PGSIZE 4096ul
extern long rr_context(unsigned long, unsigned long);
static void check(int ok)
{
    if (ok) return;
    syscall(SYS_print_str, "lab-6 USER FAILED\n");
    syscall(SYS_exit, -99);
    for (;;) ;
}
static void finish(void)
{
    syscall(200, 5, 0);
    syscall(SYS_print_str, "lab-6 USER PASS\n");
    for (;;) syscall(SYS_sleep, 1);
}

__attribute__((section(".text.entry"))) int main(void)
{
#if LAB4_SCENARIO == 1
    check(syscall(SYS_getpid) == 1);
    syscall(SYS_print_str, "proczero: hello ");
    syscall(SYS_print_str, "world!\n");
#elif LAB4_SCENARIO == 2
    syscall(SYS_print_str, "level-1!\n");
    check(syscall(SYS_fork) >= 0);
    syscall(SYS_print_str, "level-2!\n");
    check(syscall(SYS_fork) >= 0);
    syscall(SYS_print_str, "level-3!\n");
    while (syscall(SYS_wait, 0) != -1) ;
    if (syscall(SYS_getpid) != 1) syscall(SYS_exit, 0);
#elif LAB4_SCENARIO == 3
    volatile char stack[3 * PGSIZE];
    stack[0] = 41; stack[sizeof(stack)-1] = 42;
    unsigned long old = syscall(SYS_brk, 0);
    check(syscall(SYS_brk, old + PGSIZE) == (long)(old + PGSIZE));
    volatile int *heap = (void *)old;
    *heap = 51;
    volatile int *map = (void *)syscall(SYS_mmap, (1ul<<38)-(2+16*256+64*256)*PGSIZE, PGSIZE);
    check(map != 0); *map = 61;
    long pid = syscall(SYS_fork);
    check(pid >= 0);
    if (!pid) {
        check(*heap == 51 && *map == 61 && stack[0] == 41 && stack[sizeof(stack)-1] == 42);
        *heap = 52; *map = 62; stack[0] = 43;
        syscall(SYS_print_str, "lab-6 child heap/stack/mmap PASS\n");
        syscall(SYS_exit, 1234);
    }
    volatile struct { int before, status, after; } record = { 777, 0, 888 };
    check(syscall(SYS_wait, &record.status) == pid);
    check(record.status == 1234 && record.before == 777 && record.after == 888);
    check(*heap == 51 && *map == 61 && stack[0] == 41);
    syscall(SYS_print_str, "lab-6 parent isolation/int32 wait PASS\n");
#elif LAB4_SCENARIO == 4
    long pid = syscall(SYS_fork);
    check(pid >= 0);
    if (!pid) {
        unsigned long start = syscall(200, 0, 0);
        syscall(SYS_print_str, "Ready to sleep!\n");
        syscall(SYS_sleep, 30);
        check((unsigned long)syscall(200, 0, 0) - start >= 30);
        syscall(SYS_print_str, "Ready to exit!\n");
        syscall(SYS_exit, 0);
    }
    check(rr_context(5000000ul, 256) == 0);
    syscall(SYS_print_str, "lab-6 other runnable progressed\n");
    check(syscall(SYS_wait, 0) == pid);
    syscall(SYS_print_str, "Child exit!\n");
#elif LAB4_SCENARIO == 5
    check(syscall(SYS_wait, 0) == -1);
    check(syscall(0) == -1 && syscall(11) == -1 && syscall(-1) == -1);
    check(syscall(1ul<<32) == -1 && syscall(SYS_print_str, 0) == -1);
    syscall(SYS_print_int, -2147483647 - 1);
    syscall(SYS_print_str, " int32 print PASS\n");
    volatile int *map = (void *)syscall(SYS_mmap, 0, 2 * PGSIZE);
    check(map != 0);
    check(syscall(SYS_munmap, (unsigned long)map + PGSIZE, PGSIZE) == 0);
    unsigned long base = syscall(200, 1, 0);
    for (int test = 0; test < 4; test++) {
        long pid = syscall(SYS_fork);
        check(pid >= 0);
        if (!pid) {
            if (test == 1) asm volatile("ld zero, 0(zero)" ::: "memory");
            if (test == 2) asm volatile("fmv.d.x f0, zero" ::: "memory");
            syscall(SYS_exit, test == 3 ? -1234 : 1234);
        }
        syscall(SYS_sleep, 1);
        check(syscall(SYS_wait, 0x1000ul) == -1); // RX页不能作输出。
        check(syscall(SYS_wait, (unsigned long)map + PGSIZE - 2) == -1);
        volatile struct { int status, guard; } out = { 0, 0x12345678 };
        check(syscall(SYS_wait, &out.status) == pid && out.guard == 0x12345678);
        check(out.status == ((test == 1 || test == 2) ? -1 : test == 3 ? -1234 : 1234));
        check(syscall(200, 1, 0) == (long)base);
    }
    syscall(SYS_print_str, "lab-6 wait retry/user fault/resource recovery PASS\n");
#elif LAB4_SCENARIO == 6
    unsigned long base = syscall(200, 1, 0);
    int count = 0;
    for (int i = 0; i < 33; i++) {
        long pid = syscall(SYS_fork);
        if (pid == -1) break;
        if (!pid) { syscall(SYS_sleep, 15); syscall(SYS_exit, 0); }
        count++;
    }
    check(count == 31);
    for (int i = 0; i < count; i++) check(syscall(SYS_wait, 0) > 0);
    check(syscall(SYS_wait, 0) == -1 && syscall(200, 1, 0) == (long)base);
    for (int i = 0; i < 40; i++) {
        long pid = syscall(SYS_fork);
        check(pid >= 0);
        if (!pid) syscall(SYS_exit, 0);
        check(syscall(SYS_wait, 0) == pid);
    }
    check(syscall(200, 1, 0) == (long)base);
    syscall(SYS_print_str, "lab-6 32 slots/exhaustion/reuse PASS\n");
#elif LAB4_SCENARIO == 7
    for (int i = 0; i < 4; i++) {
        long pid = syscall(SYS_fork);
        check(pid >= 0);
        if (!pid) {
            syscall(SYS_print_str, "lab-6 worker START\n");
            check(rr_context(12000000ul, 256ul * (i + 1)) == 0);
            syscall(SYS_print_str, "lab-6 worker USER DONE\n");
            check(syscall(200, 4, 0) == 0);
            check(syscall(200, 3, 0) == 0);
            syscall(SYS_exit, 0);
        }
    }
    for (int i = 0; i < 4; i++) {
        int code = -1;
        check(syscall(SYS_wait, &code) > 0 && code == 0);
    }
    syscall(SYS_print_str, "lab-6 preemption/registers/sleeplock PASS\n");
#elif LAB4_SCENARIO == 8
    volatile char stack[3 * PGSIZE];
    stack[0] = 11; stack[sizeof(stack)-1] = 12;
    unsigned long heap = syscall(SYS_brk, 0);
    check(syscall(SYS_brk, heap + 2 * PGSIZE) == (long)(heap + 2 * PGSIZE));
    volatile char *map = (void *)syscall(SYS_mmap, 0, 2 * PGSIZE);
    check(map != 0); map[0] = 13;
    unsigned long base = syscall(200, 1, 0);
    int failures = 0;
    for (int n = 0; n < 64; n++) {
        syscall(200, 2, n);
        long pid = syscall(SYS_fork);
        if (!pid) syscall(SYS_exit, 0);
        if (pid != -1) { check(syscall(SYS_wait, 0) == pid); break; }
        failures++;
        check(syscall(200, 1, 0) == (long)base);
        check(stack[0] == 11 && stack[sizeof(stack)-1] == 12 && map[0] == 13);
    }
    check(failures > 10 && failures < 64 && syscall(200, 1, 0) == (long)base);
    syscall(SYS_print_str, "lab-6 fork allocation rollback PASS\n");
    long pid = syscall(SYS_fork);
    check(pid >= 0);
    if (!pid) {
        long grandchild = syscall(SYS_fork);
        check(grandchild >= 0);
        if (!grandchild) { syscall(SYS_sleep, 3); syscall(SYS_exit, 9); }
        syscall(SYS_exit, 7);
    }
    int seen = 0;
    for (int i = 0; i < 2; i++) {
        int code = 0;
        check(syscall(SYS_wait, &code) > 0);
        if (code == 7) seen |= 1;
        if (code == 9) seen |= 2;
    }
    check(seen == 3 && syscall(SYS_wait, 0) == -1 && syscall(200, 1, 0) == (long)base);
    syscall(SYS_print_str, "lab-6 orphan adoption/reap PASS\n");
#elif LAB4_SCENARIO == 9
    long pid = syscall(SYS_fork);
    check(pid >= 0);
    if (pid) asm volatile("ld zero, 0(zero)" ::: "memory");
    syscall(SYS_sleep, 3);
    check(syscall(200, 6, 0) == 1); // 首进程保留僵尸，其他进程继续。
    syscall(SYS_print_str, "lab-6 first fault retained ZOMBIE PASS\n");
#elif LAB4_SCENARIO == 10 || LAB4_SCENARIO == 11
    // 首进程退出前后的两类孤儿；观察者继承相同地址空间以比较完整资源基线。
    unsigned long base = syscall(200, 1, 0);
    long observer = syscall(SYS_fork);
    check(observer >= 0);
    if (observer) {
        long early = syscall(SYS_fork);
        check(early >= 0);
        if (!early) {
            check(syscall(SYS_mmap, 0, 3 * PGSIZE) != 0);
            syscall(SYS_exit, 7);
        }
        long late = syscall(SYS_fork);
        check(late >= 0);
        if (!late) {
            // 父进程在PID1死亡后再退出，测试后续孤儿不会引用已复用槽。
            syscall(SYS_sleep, 4);
            long grandchild = syscall(SYS_fork);
            check(grandchild >= 0);
            if (!grandchild) {
                check(syscall(SYS_mmap, 0, 2 * PGSIZE) != 0);
                syscall(SYS_sleep, 1);
                syscall(SYS_exit, 9);
            }
            syscall(SYS_exit, 8);
        }
        while (!syscall(200, 6, 0)) syscall(SYS_sleep, 1);
#if LAB4_SCENARIO == 11
        asm volatile("ld zero, 0(zero)" ::: "memory");
#else
        syscall(SYS_exit, 42);
#endif
        check(0);
    }
    unsigned long start = syscall(200, 0, 0);
    while (syscall(200, 1, 0) != (long)base || syscall(200, 6, 0)) {
        check((unsigned long)syscall(200, 0, 0) - start < 30);
        syscall(SYS_sleep, 1);
    }
    check(syscall(SYS_wait, 0) == -1);
    syscall(SYS_print_str, "lab-6 init/orphan pages and slots reclaimed PASS\n");
    // 有存活父进程时必须保留僵尸和退出码，坏wait地址仍可重试。
    long child = syscall(SYS_fork);
    check(child >= 0);
    if (!child) syscall(SYS_exit, 1234);
    while (!syscall(200, 6, 0)) syscall(SYS_sleep, 1);
    check(syscall(SYS_wait, 0x1000ul) == -1 && syscall(200, 6, 0) == 1);
    int code = 0;
    check(syscall(SYS_wait, &code) == child && code == 1234);
    check(syscall(200, 1, 0) == (long)base);
    // 持续复用包括原PID1在内的槽；普通父进程继续正常fork/wait。
    for (int i = 0; i < 40; i++) {
        child = syscall(SYS_fork);
        check(child >= 0);
        if (!child) syscall(SYS_exit, i);
        code = -1;
        check(syscall(SYS_wait, &code) == child && code == i);
    }
    check(syscall(200, 1, 0) == (long)base && !syscall(200, 6, 0));
    syscall(SYS_print_str, "lab-6 live-parent wait and post-init slot reuse PASS\n");
#elif LAB4_SCENARIO == 12
    check(syscall(SYS_getpid) == 1);
    check(syscall(SYS_mmap, 0, 3 * PGSIZE) != 0);
    syscall(SYS_exit, 0); // 无用户进程存活时，scheduler仍须在安全栈回收最后一个任务。
    check(0);
#else
#error unsupported Lab6 test scenario
#endif
    finish();
    return 0;
}
