#include "mod.h"
#include "../../user/syscall_num.h"
#if AEGIS

static agent_group_t boot_group;
#if AGENT_SCHED
static agent_group_t managed[AGENT_GROUP_CAPACITY - 1];
static bool registered[AGENT_GROUP_CAPACITY - 1];
static uint64 next_group_id;
#endif
#if AEGIS_AUDIT
static spinlock_t audit_lock;
static agent_event_t events[AGENT_AUDIT_CAPACITY];
static uint64 sequence;
#if !AEGIS_AUDIT_SUCCESS
static uint64 filtered;
#endif
#endif

void agent_group_init(agent_group_t *g, uint64 id, uint64 pages,
                      uint64 processes, uint64 syscall_mask)
{
    assert(g && !(syscall_mask & ~AGENT_SYSCALL_MASK), "agent: invalid policy");
    memset(g, 0, sizeof(*g));
    spinlock_init(&g->lock, "agent.group");
    g->id = id;
    g->page_limit = pages;
    g->process_limit = processes;
    g->syscall_mask = syscall_mask;
#if AGENT_SCHED
    g->weight = 1;
    g->member_cursor = PROC_SLOTS - 1;
#endif
}

void agent_init(void)
{
#if AEGIS_CONTROL
    agent_control_init(&boot_group);
#endif
#if AGENT_SCHED
    memset(registered, 0, sizeof(registered));
    next_group_id = 2;
#endif
#if AEGIS_AUDIT
    spinlock_init(&audit_lock, "agent.audit");
    sequence = 0;
#if !AEGIS_AUDIT_SUCCESS
    filtered = 0;
#endif
#endif
#if defined(PROC_TEST) && LAB4_SCENARIO == 31
    agent_group_init(&boot_group, 1, 64, PROC_SLOTS, AGENT_SYSCALL_MASK & ~(1ul << SYS_fork));
#elif defined(PROC_TEST) && LAB4_SCENARIO == 32
    agent_group_init(&boot_group, 1, 7, PROC_SLOTS, AGENT_SYSCALL_MASK);
#elif defined(PROC_TEST) && LAB4_SCENARIO == 33
    agent_group_init(&boot_group, 1, 64, 1, AGENT_SYSCALL_MASK);
#elif defined(AGENT_TEST)
    agent_group_init(&boot_group, 1, 4, 1, AGENT_SYSCALL_MASK & ~(1ul << SYS_copyout));
#else
    agent_group_init(&boot_group, 1, 64, PROC_SLOTS, AGENT_SYSCALL_MASK);
#endif
}

void agent_record(proc_t *p, uint64 kind, uint64 detail, uint64 result)
{
#if AEGIS_AUDIT
    if (!p || !p->agent)
        return;
#if !AEGIS_AUDIT_SUCCESS
    // Concept: kernel event filtering (docs.kernel.org/trace/events.html).
    // 只过滤成功完成事件；拒绝、分配失败、生命周期和故障仍入环。
    if (kind == AGENT_SYSCALL && result == 0)
    {
        __atomic_fetch_add(&filtered, 1, __ATOMIC_RELAXED);
        return;
    }
#endif
    agent_group_t *g = p->agent;
    spinlock_acquire(&g->lock);
    uint64 pages = g->pages, id = g->id;
    spinlock_release(&g->lock);
    spinlock_acquire(&audit_lock);
    uint64 next = ++sequence;
    events[(next - 1) % AGENT_AUDIT_CAPACITY] =
        (agent_event_t){next, r_time(), id, (uint64)p->pid, kind, detail, result, pages};
    spinlock_release(&audit_lock);
#else
    (void)p; (void)kind; (void)detail; (void)result;
#endif
}

void agent_snapshot(agent_group_t *g, agent_stats_t *out)
{
    assert(g && out, "agent_snapshot: NULL argument");
    spinlock_acquire(&g->lock);
    *out = (agent_stats_t){g->id, g->page_limit, g->pages, g->peak_pages,
                          g->process_limit, g->processes, g->syscall_mask,
                          g->quota_denied, g->capability_denied, g->allocation_failed};
    spinlock_release(&g->lock);
}

// 内核管理接口只允许收紧；不得在活动用量之下设置限额或增加权限。
int agent_restrict(agent_group_t *g, uint64 pages, uint64 processes, uint64 syscall_mask)
{
    spinlock_acquire(&g->lock);
    if (pages > g->page_limit || pages < g->pages || processes > g->process_limit ||
        processes < g->processes || (syscall_mask & ~g->syscall_mask))
    {
        spinlock_release(&g->lock);
        return -1;
    }
    g->page_limit = pages;
    g->process_limit = processes;
    g->syscall_mask = syscall_mask;
    spinlock_release(&g->lock);
    return 0;
}

int agent_attach(proc_t *p, agent_group_t *g, uint64 initial_pages)
{
    assert(p && g, "agent_attach: NULL owner");
    if (p->agent)
        return -1;
    spinlock_acquire(&g->lock);
    if (g->processes >= g->process_limit || initial_pages > g->page_limit - g->pages)
    {
        g->quota_denied++;
        spinlock_release(&g->lock);
        // 失败时尚未入组；只用临时事件主体解释被拒绝的目标组，不发布p->agent。
        proc_t attempt = { .pid = p->pid, .agent = g };
        agent_record(&attempt, AGENT_QUOTA_DENY, initial_pages, (uint64)-1);
        return -1;
    }
    g->processes++;
    g->pages += initial_pages;
    if (g->pages > g->peak_pages) g->peak_pages = g->pages;
    p->agent_pages = initial_pages;
    p->agent = g;
    spinlock_release(&g->lock);
    agent_record(p, AGENT_ATTACH, initial_pages, 0);
    return 0;
}

int agent_attach_boot(proc_t *p)
{
    return agent_attach(p, &boot_group, 2);
}

void agent_boot_check(void)
{
    assert(!boot_group.pages && !boot_group.processes, "agent: boot group leaked");
#if AGENT_SCHED
    for (int i = 0; i < AGENT_GROUP_CAPACITY - 1; i++)
    {
        assert(!registered[i] || (!managed[i].pages && !managed[i].processes),
               "agent: managed group leaked");
        registered[i] = false;
    }
#endif
    printf("aegis group cleanup PASS\n");
}

void agent_detach(proc_t *p)
{
    if (!p->agent)
        return;
    agent_group_t *g = p->agent;
    spinlock_acquire(&g->lock);
    assert(g->processes && g->pages >= p->agent_pages, "agent_detach: accounting");
    g->pages -= p->agent_pages;
    g->processes--;
    p->agent_pages = 0;
    spinlock_release(&g->lock);
    agent_record(p, AGENT_DETACH, 0, 0);
    p->agent = NULL;
}

int agent_charge(pgtbl_t root, uint64 pages)
{
    proc_t *p = myproc();
    if (!p || p->pgtbl != root || !p->agent || !pages)
        return 0;
    agent_group_t *g = p->agent;
    spinlock_acquire(&g->lock);
    if (pages > g->page_limit - g->pages)
    {
        g->quota_denied++;
        spinlock_release(&g->lock);
        agent_record(p, AGENT_QUOTA_DENY, pages, (uint64)-1);
        return -1;
    }
    g->pages += pages;
    if (g->pages > g->peak_pages) g->peak_pages = g->pages;
    p->agent_pages += pages;
    spinlock_release(&g->lock);
    return 0;
}

void agent_uncharge(pgtbl_t root, uint64 pages)
{
    proc_t *p = myproc();
    if (!p || p->pgtbl != root || !p->agent || !pages)
        return;
    agent_group_t *g = p->agent;
    spinlock_acquire(&g->lock);
    assert(pages <= p->agent_pages && pages <= g->pages, "agent_uncharge: accounting");
    p->agent_pages -= pages;
    g->pages -= pages;
    spinlock_release(&g->lock);
}

void agent_allocation_failed(pgtbl_t root, uint64 reason)
{
    proc_t *p = myproc();
    if (!p || p->pgtbl != root || !p->agent)
        return;
    assert(reason >= AGENT_ALLOC_STAGE && reason <= AGENT_ALLOC_TABLE,
           "agent_allocation_failed: invalid reason");
    agent_group_t *g = p->agent;
    spinlock_acquire(&g->lock);
    g->allocation_failed++;
    spinlock_release(&g->lock);
    agent_record(p, AGENT_ALLOC_FAIL, reason, (uint64)-1);
}

void agent_clone_allocation_failed(agent_group_t *group, int pid)
{
    // 调用者已完成clone回滚，并以源成员或注册表pin稳定持有目标组。
    spinlock_acquire(&group->lock);
    group->allocation_failed++;
    spinlock_release(&group->lock);
    proc_t attempt = { .pid = pid, .agent = group };
    agent_record(&attempt, AGENT_ALLOC_FAIL, AGENT_ALLOC_CLONE, (uint64)-1);
}

void agent_audit_snapshot(agent_audit_stats_t *out)
{
    assert(out != NULL, "agent_audit_snapshot: NULL output");
    *out = (agent_audit_stats_t){0};
#if AEGIS_AUDIT
    spinlock_acquire(&audit_lock);
    out->recorded = sequence;
    out->overwritten = sequence > AGENT_AUDIT_CAPACITY ? sequence - AGENT_AUDIT_CAPACITY : 0;
    spinlock_release(&audit_lock);
#if !AEGIS_AUDIT_SUCCESS
    out->filtered = __atomic_load_n(&filtered, __ATOMIC_RELAXED);
#endif
#endif
}

bool agent_allowed(proc_t *p, uint64 number)
{
    if (!p->agent)
        return true;
    agent_group_t *g = p->agent;
    spinlock_acquire(&g->lock);
    bool allowed = number <= SYS_MAX_NUM && (g->syscall_mask & (1ul << number));
    if (!allowed) g->capability_denied++;
    spinlock_release(&g->lock);
    return allowed;
}

uint32 agent_audit_read(uint64 after, agent_event_t *out, uint32 capacity, uint64 *lost)
{
    assert(lost && (out || !capacity), "agent_audit_read: invalid buffer");
#if AEGIS_AUDIT
    spinlock_acquire(&audit_lock);
    *lost = 0;
    uint32 count = 0;
    if (after < sequence)
    {
        uint64 oldest = sequence > AGENT_AUDIT_CAPACITY ? sequence - AGENT_AUDIT_CAPACITY + 1 : 1;
        uint64 first = after + 1;
        if (first < oldest) { *lost = oldest - first; first = oldest; }
        for (uint64 i = first; i <= sequence && count < capacity; i++)
            out[count++] = events[(i - 1) % AGENT_AUDIT_CAPACITY];
    }
    spinlock_release(&audit_lock);
    return count;
#else
    (void)after;
    *lost = 0;
    return 0;
#endif
}

void agent_audit_dump(void)
{
    // 每次只在锁内复制一条；串口输出完全在锁外，避免扩大热路径临界区。
    uint64 cursor = 0, lost;
    agent_event_t event;
    while (agent_audit_read(cursor, &event, 1, &lost))
    {
        if (lost) printf("aegis audit lost=%d\n", (int)lost);
        printf("aegis audit seq=%d group=%d pid=%d kind=%d detail=%p result=%p pages=%d\n",
               (int)event.sequence, (int)event.group, (int)event.pid, (int)event.kind,
               event.detail, event.result, (int)event.pages);
        cursor = event.sequence;
    }
}

#if AGENT_SCHED
static void managed_owner(void)
{
    assert((uint64)mycpuid() == boot_hartid && !intr_get() && !mycpu()->noff,
           "agent management: invalid owner");
}

uint64 agent_managed_create(const agent_policy_t *policy, uint64 allowed_mask)
{
    managed_owner();
    if (!policy || !policy->page_limit || policy->page_limit > 64 ||
        !policy->process_limit || policy->process_limit > PROC_SLOTS ||
        !policy->weight || policy->weight > 16 ||
        (policy->syscall_mask & ~AGENT_SYSCALL_MASK) ||
        (policy->syscall_mask & ~allowed_mask) || next_group_id > 0x7ffffffffffffffful)
        return (uint64)-1;
    for (int i = 0; i < AGENT_GROUP_CAPACITY - 1; i++)
        if (!registered[i])
        {
            agent_group_init(&managed[i], next_group_id++, policy->page_limit,
                             policy->process_limit, policy->syscall_mask);
            managed[i].weight = policy->weight;
            registered[i] = true;
            return managed[i].id;
        }
    return (uint64)-1;
}

agent_group_t *agent_managed_find(uint64 id)
{
    managed_owner();
    if (id == boot_group.id) return &boot_group;
    for (int i = 0; i < AGENT_GROUP_CAPACITY - 1; i++)
        if (registered[i] && managed[i].id == id) return &managed[i];
    return NULL;
}

int agent_managed_remove(uint64 id)
{
    managed_owner();
    for (int i = 0; i < AGENT_GROUP_CAPACITY - 1; i++)
        if (registered[i] && managed[i].id == id)
        {
            agent_group_t *g = &managed[i];
            spinlock_acquire(&g->lock);
            bool busy = g->processes || g->pages;
            spinlock_release(&g->lock);
            if (busy) return -1;
            registered[i] = false;
            return 0;
        }
    return -1;
}

int agent_set_weight(agent_group_t *g, uint64 weight)
{
    managed_owner();
    if (!g || !weight || weight > 16) return -1;
    spinlock_acquire(&g->lock);
    g->weight = weight;
    spinlock_release(&g->lock);
    return 0;
}

void agent_get_info(agent_group_t *g, agent_info_t *out)
{
    spinlock_acquire(&g->lock);
    *out = (agent_info_t){g->id, g->page_limit, g->pages, g->process_limit,
                         g->processes, g->syscall_mask, g->weight};
    spinlock_release(&g->lock);
}

int agent_managed_list(agent_group_t **out)
{
    managed_owner();
    int n = 0;
    out[n++] = &boot_group;
    for (int i = 0; i < AGENT_GROUP_CAPACITY - 1; i++)
        if (registered[i]) out[n++] = &managed[i];
    return n;
}
#endif
#endif
