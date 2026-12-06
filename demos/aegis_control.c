#include "../src/user/agent_control.h"
#define PAGE 4096ul
static void check(int ok)
{
    if (ok) return;
    syscall(SYS_print_str, "contest demo FAILED\n");
    for (;;) syscall(SYS_sleep, 1);
}
__attribute__((section(".text.entry"))) int main(void)
{
    syscall(SYS_print_str, "AegisOS: group quota and audit on Lab6\n");
    aegis_limits_t limits = { 8, 1, (1ul << (SYS_agentctl + 1)) - 2 };
    long group = aegis_create(&limits);
    check(group > 1);
    long pid = aegis_spawn(group);
    check(pid >= 0);
    if (!pid) {
        aegis_status_t s;
        check(aegis_status(0, &s) == 0 && s.id == (unsigned long)group && s.pages == 2);
        unsigned long area = syscall(SYS_mmap, 0, 6 * PAGE);
        check(area != 0);
        *(volatile int *)area = 2026;
        check(syscall(SYS_mmap, 0, PAGE) == 0);
        check(syscall(SYS_fork) == -1);
        check(aegis_status(0, &s) == 0 && s.pages == 8 && s.quota_denied == 2);
        syscall(SYS_print_str, "worker: page and member limits enforced\n");
        check(aegis_create(&limits) == -1);
        syscall(SYS_print_str, "worker: management privilege denied\n");
        syscall(SYS_exit, 1234);
    }
    int status = 0;
    check(syscall(SYS_wait, &status) == pid && status == 1234);
    aegis_status_t s;
    check(aegis_status(group, &s) == 0 && !s.pages && !s.processes && s.peak_pages == 8);
    syscall(SYS_print_str, "manager: wait restored group resources\n");
    aegis_event_t events[AEGIS_CONTROL_AUDIT_BATCH];
    aegis_audit_request_t audit = { 0, AEGIS_CONTROL_AUDIT_BATCH, (unsigned long)events, 0, 0 };
    int quota = 0, denied = 0, exited = 0;
    for (int batch = 0; batch < 8; batch++) {
        check(aegis_audit(&audit) == 0 && audit.lost == 0);
        if (!audit.count) break;
        for (unsigned long i = 0; i < audit.count; i++) {
            if (events[i].group == (unsigned long)group) {
                if (events[i].kind == AEGIS_EVENT_QUOTA_DENY) quota++;
                if (events[i].kind == AEGIS_EVENT_CAP_DENY) denied++;
                if (events[i].kind == AEGIS_EVENT_EXIT) exited++;
            }
            audit.after = events[i].sequence;
        }
    }
#if AEGIS_AUDIT
    check(quota == 2 && denied == 1 && exited == 1);
    syscall(SYS_print_str, "manager: audit explains quota, denial and exit\n");
#else
    (void)quota; (void)denied; (void)exited;
#endif
    check(aegis_remove(group) == 0 && aegis_status(group, &s) == -1);
    syscall(SYS_print_str, "contest demo PASS\n");
    for (;;) syscall(SYS_sleep, 10);
}
