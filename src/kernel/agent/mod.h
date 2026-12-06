#pragma once
#include "../proc/mod.h"

#define AGENT_AUDIT_CAPACITY 64
#if AEGIS_CONTROL
#define AGENT_SYSCALL_MASK 4094ul
#elif LAB6
#define AGENT_SYSCALL_MASK 2046ul
#elif AGENT_SCHED
#define AGENT_SYSCALL_MASK 16383ul
#elif PROC_LIFECYCLE
#define AGENT_SYSCALL_MASK 8191ul
#else
#define AGENT_SYSCALL_MASK 255ul
#endif
enum { AGENT_ATTACH = 1, AGENT_DETACH, AGENT_SYSCALL,
       AGENT_CAP_DENY, AGENT_QUOTA_DENY, AGENT_FAULT, AGENT_ALLOC_FAIL, AGENT_PROCESS_EXIT,
       AGENT_POLICY_UPDATE, AGENT_GROUP_CREATE, AGENT_GROUP_REMOVE };
enum { AGENT_ALLOC_STAGE = 1, AGENT_ALLOC_DATA, AGENT_ALLOC_TABLE, AGENT_ALLOC_CLONE };

typedef struct agent_group {
    spinlock_t lock;
    uint64 id, page_limit, pages, process_limit, processes, syscall_mask;
    uint64 peak_pages, quota_denied, capability_denied, allocation_failed;
#if AGENT_SCHED
    uint64 weight;
    // 仅启动hart调度器持有；资源计数仍由上面的组锁保护。
    uint64 virtual_time, remainder, divisor;
    int member_cursor;
    bool ready;
#endif
} agent_group_t;

typedef struct agent_stats {
    uint64 id, page_limit, pages, peak_pages, process_limit, processes;
    uint64 syscall_mask, quota_denied, capability_denied, allocation_failed;
} agent_stats_t;

typedef struct agent_audit_stats {
    uint64 recorded, filtered, overwritten;
} agent_audit_stats_t;

typedef struct agent_event {
    uint64 sequence, time, group, pid, kind, detail, result, pages;
} agent_event_t;

void agent_init(void);
void agent_group_init(agent_group_t *g, uint64 id, uint64 pages,
                      uint64 processes, uint64 syscall_mask);
int agent_attach(proc_t *p, agent_group_t *g, uint64 initial_pages);
int agent_attach_boot(proc_t *p);
void agent_boot_check(void);
void agent_detach(proc_t *p);
void agent_snapshot(agent_group_t *g, agent_stats_t *out);
int agent_restrict(agent_group_t *g, uint64 pages, uint64 processes, uint64 syscall_mask);
int agent_charge(pgtbl_t root, uint64 pages);
void agent_uncharge(pgtbl_t root, uint64 pages);
void agent_allocation_failed(pgtbl_t root, uint64 reason);
void agent_clone_allocation_failed(agent_group_t *group, int pid);
bool agent_allowed(proc_t *p, uint64 number);
void agent_record(proc_t *p, uint64 kind, uint64 detail, uint64 result);
uint32 agent_audit_read(uint64 after, agent_event_t *out, uint32 capacity, uint64 *lost);
void agent_audit_dump(void);
void agent_audit_snapshot(agent_audit_stats_t *out);
#ifdef AGENT_TEST
void agent_self_test(void);
void agent_test_worker(void);
#endif

#if AGENT_SCHED
#include "../../user/agent_abi.h"
#define AGENT_GROUP_CAPACITY 4
// 管理表只由启动hart在关中断、无锁的内核上下文操作。
uint64 agent_managed_create(const agent_policy_t *policy, uint64 allowed_mask);
agent_group_t *agent_managed_find(uint64 id);
int agent_managed_remove(uint64 id);
int agent_set_weight(agent_group_t *g, uint64 weight);
void agent_get_info(agent_group_t *g, agent_info_t *out);
int agent_managed_list(agent_group_t **out);
#endif

#if AEGIS_CONTROL
#include "../../user/agent_control_abi.h"
void agent_control_init(agent_group_t *root);
uint64 agent_control(uint64 command, uint64 value, uint64 argument);
#endif
