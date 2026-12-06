#include "../src/user/agent_control.h"
#define PAGE 4096ul
#define MASK ((1ul << (SYS_agentctl + 1)) - 2)
static void check_at(int ok, int line)
{
    if (ok) return;
    syscall(SYS_print_str, "control USER FAILED line=");
    syscall(SYS_print_int, line);
    syscall(SYS_print_str, "\n");
    syscall(SYS_exit, -99);
    for (;;) ;
}
#define check(ok) check_at((ok), __LINE__)
#if LAB4_SCENARIO != 5
static void child_exit(int status)
{
    syscall(SYS_exit, status);
    for (;;) ;
}
#endif
static void finish(void)
{
    syscall(SYS_print_str, "control USER PASS\n");
    for (;;) syscall(SYS_sleep, 1);
}
__attribute__((section(".text.entry"))) int main(void)
{
#if LAB4_SCENARIO != 5
    aegis_limits_t limits = { 8, 2, MASK };
#endif
    aegis_status_t s;
    check(aegis_status(0, &s) == 0 && s.version == 1 && s.id == 1 && s.pages == 2);
#if LAB4_SCENARIO == 1
    check(aegis_create(0) == -1);
    limits.page_limit = 0; check(aegis_create(&limits) == -1);
    limits.page_limit = 1ul << 32; check(aegis_create(&limits) == -1);
    limits.page_limit = 8; limits.syscall_mask = MASK | (1ul << 32);
    check(aegis_create(&limits) == -1); limits.syscall_mask = MASK;
    check(aegis_spawn(0) == -1 && aegis_restrict(0, &limits) == -1);
    long a = aegis_create(&limits), b = aegis_create(&limits), c = aegis_create(&limits);
    check(a > 1 && b > a && c > b && aegis_create(&limits) == -1);
    check(aegis_remove(1) == -1 && aegis_status(a, (void *)0x1000) == -1);
    check(aegis_remove(b) == 0 && aegis_spawn(b) == -1 && aegis_status(b, &s) == -1);
    long d = aegis_create(&limits);
    check(d > c && aegis_remove(b) == -1 && aegis_remove(d) == 0);
    check(aegis_remove(a) == 0 && aegis_remove(c) == 0);
    long pid = syscall(SYS_fork);
    check(pid >= 0);
    if (!pid) { check(aegis_create(&limits) == -1); child_exit(0); }
    int code = -1;
    check(syscall(SYS_wait, &code) == pid && code == 0);
    check(syscall(SYS_agentctl, 1ul << 32, 0, 0) == -1);
    syscall(SYS_print_str, "control registry/stale ID/non-inherited manager PASS\n");
#elif LAB4_SCENARIO == 2
    limits.process_limit = 1;
    long group = aegis_create(&limits); check(group > 1);
    long pid = aegis_spawn(group); check(pid >= 0);
    if (!pid) {
        check(aegis_create(&limits) == -1 && aegis_spawn(1) == -1);
        check(aegis_remove(group) == -1 && aegis_restrict(group, &limits) == -1);
        check(aegis_status(1, &s) == -1 && aegis_audit(0) == -1);
        check(aegis_status(0, &s) == 0 && s.pages == 2 && s.processes == 1);
        unsigned long area = syscall(SYS_mmap, 0, 6 * PAGE);
        check(area != 0); *(volatile int *)area = 2026;
        check(syscall(SYS_mmap, 0, PAGE) == 0 && syscall(SYS_fork) == -1);
        check(*(volatile int *)area == 2026);
        check(aegis_status(0, &s) == 0 && s.pages == 8 && s.quota_denied == 2 && s.capability_denied == 6);
        child_exit(1234);
    }
    // 子退出后仍占预算及成员；只有wait成功后才能删除。
    syscall(SYS_sleep, 2);
    check(aegis_status(group, &s) == 0 && s.pages == 8 && s.processes == 1);
    check(aegis_remove(group) == -1 && aegis_spawn(group) == -1);
    int code = 0; check(syscall(SYS_wait, &code) == pid && code == 1234);
    check(aegis_status(group, &s) == 0 && !s.pages && !s.processes && s.peak_pages == 8);
    check(aegis_remove(group) == 0);
    syscall(SYS_print_str, "control page/member quotas/zombie accounting/permissions PASS\n");
#elif LAB4_SCENARIO == 3
    limits.page_limit = 5;
    long group = aegis_create(&limits); check(group > 1);
    long pid = aegis_spawn(group); check(pid >= 0);
    if (!pid) {
        long child = syscall(SYS_fork); check(child >= 0);
        do { check(aegis_status(0, &s) == 0); } while (s.processes != 2);
        unsigned long area = syscall(SYS_mmap, 0, PAGE);
        if (area) {
            *(volatile int *)area = 77;
            do { check(aegis_status(0, &s) == 0); } while (!s.quota_denied);
            check(s.pages == 5 && *(volatile int *)area == 77);
            // 保持成功的映射直到对方确已因配额失败；无固定计时假设。
        }
        if (!child) child_exit(area ? 1 : 0);
        int code = -1;
        check(syscall(SYS_wait, &code) == child && code + (area ? 1 : 0) == 1);
        child_exit(0);
    }
    int code = -1; check(syscall(SYS_wait, &code) == pid && code == 0);
    check(aegis_status(group, &s) == 0 && !s.pages && !s.processes && s.peak_pages == 5 && s.quota_denied == 1);
    check(aegis_remove(group) == 0);
    syscall(SYS_print_str, "control two tasks/last page exactly one winner PASS\n");
#elif LAB4_SCENARIO == 4
    long group = aegis_create(&limits); check(group > 1);
    long pid = aegis_spawn(group); check(pid >= 0);
    if (!pid) {
        do { check(aegis_status(0, &s) == 0); } while (s.page_limit != 2);
        check(syscall(SYS_mmap, 0, PAGE) == 0 && syscall(SYS_fork) == -1);
        check(aegis_restrict(group, &limits) == -1);
        child_exit(0);
    }
    aegis_limits_t tight = { 1, 1, MASK };
    check(aegis_restrict(group, &tight) == -1); // 当前占用2页。
    tight.page_limit = 2; tight.syscall_mask &= ~(1ul << SYS_mmap);
    check(aegis_restrict(group, &tight) == 0 && aegis_restrict(group, &limits) == -1);
    int code = -1; check(syscall(SYS_wait, &code) == pid && code == 0);
    check(aegis_status(group, &s) == 0 && !s.pages && s.capability_denied == 2 && s.quota_denied == 1);
    check(aegis_remove(group) == 0);
    syscall(SYS_print_str, "control live restriction/no privilege expansion PASS\n");
#elif LAB4_SCENARIO == 5
    aegis_event_t events[AEGIS_CONTROL_AUDIT_BATCH];
    aegis_audit_request_t req = { 0, 9, (unsigned long)events, 0, 0 };
    check(aegis_audit(&req) == -1);
    req.capacity = 1ul << 32; check(aegis_audit(&req) == -1);
    check(aegis_audit(0) == -1 && aegis_audit((void *)0x1000) == -1);
    for (int i = 0; i < 90; i++) check(syscall(123456) == -1);
    req.capacity = AEGIS_CONTROL_AUDIT_BATCH; req.events = 0;
#if AEGIS_AUDIT
    check(aegis_audit(&req) == -1);
#endif
    req.events = (unsigned long)events;
    check(aegis_audit(&req) == 0);
#if AEGIS_AUDIT
    check(req.count == 8 && req.lost > 0);
    unsigned long last = 0;
    for (unsigned long i = 0; i < req.count; i++) {
        check(events[i].sequence > last && events[i].group == 1 && events[i].pid == 1);
        check(events[i].kind == AEGIS_EVENT_SYSCALL && events[i].detail == 123456 && (long)events[i].result == -1);
        last = events[i].sequence;
    }
    // 同一游标读取不消费，不产生自己的成功事件。
    unsigned long first = events[0].sequence;
    check(aegis_audit(&req) == 0 && events[0].sequence == first);
#else
    check(!req.count && !req.lost);
#endif
    req.after = ~0ul;
    check(aegis_audit(&req) == 0 && !req.count && !req.lost);
    req.after = 0; req.capacity = 0; req.events = ~0ul;
    check(aegis_audit(&req) == 0 && !req.count);
    syscall(SYS_print_str, "control audit bounds/overflow/retry/future cursor PASS\n");
#elif LAB4_SCENARIO == 6
    long child = syscall(SYS_fork);
    check(child >= 0);
    if (child) child_exit(0);
    // 管理者退出，孩子必须先等到原根组只剩自己，证明预算已归还。
    int recovered = 0;
    for (int i = 0; i < 30; i++) {
        check(aegis_status(0, &s) == 0);
        if (s.pages == 2 && s.processes == 1) { recovered = 1; break; }
        syscall(SYS_sleep, 1);
    }
    check(recovered && aegis_create(&limits) == -1 && aegis_audit(0) == -1);
    // 第一次fork复用原PID1槽；该槽也不得保留manager身份。
    for (int i = 0; i < 40; i++) {
        child = syscall(SYS_fork);
        check(child >= 0);
        if (!child) {
            check(aegis_create(&limits) == -1 && aegis_spawn(1) == -1);
            child_exit(1234);
        }
        int code = 0;
        check(syscall(SYS_wait, &code) == child && code == 1234);
    }
    check(aegis_status(0, &s) == 0 && s.pages == 2 && s.processes == 1);
    syscall(SYS_print_str, "control init reaped/budget restored/no inherited manager PASS\n");
#else
#error unsupported control test scenario
#endif
    finish();
    return 0;
}
