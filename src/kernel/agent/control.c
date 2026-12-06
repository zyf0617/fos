#include "mod.h"
#include "../../user/syscall_num.h"
#if AEGIS_CONTROL

typedef struct control_group {
    agent_group_t group;
    bool live;
    uint64 pins;
} control_group_t;
static control_group_t groups[AEGIS_CONTROL_GROUPS - 1];
static spinlock_t registry_lock;
static agent_group_t *root_group;
static uint64 next_id;

_Static_assert((int)AGENT_GROUP_REMOVE == (int)AEGIS_EVENT_REMOVE, "event kind ABI");
_Static_assert(sizeof(agent_event_t) == sizeof(aegis_event_t), "audit event layout");
_Static_assert(__builtin_offsetof(agent_event_t, pages) == __builtin_offsetof(aegis_event_t, pages),
               "audit event field layout");

void agent_control_init(agent_group_t *root)
{
    spinlock_init(&registry_lock, "agent.registry");
    root_group = root;
    next_id = 2;
}

// 返回后可以释放注册表锁；pin保护空组在复制/查询/收紧期间不被删除复用。
static agent_group_t *pin(uint64 id)
{
    if (id == root_group->id) return root_group;
    agent_group_t *g = NULL;
    spinlock_acquire(&registry_lock);
    for (int i = 0; i < AEGIS_CONTROL_GROUPS - 1; i++)
        if (groups[i].live && groups[i].group.id == id)
        {
            groups[i].pins++;
            g = &groups[i].group;
            break;
        }
    spinlock_release(&registry_lock);
    return g;
}

static void unpin(agent_group_t *g)
{
    if (g == root_group) return;
    spinlock_acquire(&registry_lock);
    bool found = false;
    for (int i = 0; i < AEGIS_CONTROL_GROUPS - 1; i++)
        if (&groups[i].group == g)
        {
            assert(groups[i].live && groups[i].pins, "agent control: invalid pin");
            groups[i].pins--;
            found = true;
            break;
        }
    assert(found, "agent control: missing group");
    spinlock_release(&registry_lock);
}

static uint64 denied(proc_t *p)
{
    spinlock_acquire(&p->agent->lock);
    p->agent->capability_denied++;
    spinlock_release(&p->agent->lock);
    agent_record(p, AGENT_CAP_DENY, SYS_agentctl, (uint64)-1);
    return (uint64)-1;
}

static uint64 create(proc_t *p, uint64 address)
{
    aegis_limits_t limits;
    if (uvm_copyin(p->pgtbl, (uint64)&limits, address, sizeof(limits))) return (uint64)-1;
    agent_stats_t source;
    agent_snapshot(p->agent, &source);
    if (!limits.page_limit || limits.page_limit > 64 || !limits.process_limit ||
        limits.process_limit > PROC_SLOTS || (limits.syscall_mask & ~source.syscall_mask) ||
        (limits.syscall_mask & ~AGENT_SYSCALL_MASK)) return (uint64)-1;
    uint64 id = (uint64)-1;
    spinlock_acquire(&registry_lock);
    if (next_id <= 0x7ffffffffffffffful)
        for (int i = 0; i < AEGIS_CONTROL_GROUPS - 1; i++)
            if (!groups[i].live)
            {
                assert(groups[i].pins == 0, "agent control: reuse pinned group");
                id = next_id++;
                agent_group_init(&groups[i].group, id, limits.page_limit,
                                 limits.process_limit, limits.syscall_mask);
                groups[i].live = true;
                break;
            }
    spinlock_release(&registry_lock);
    if (id != (uint64)-1) agent_record(p, AGENT_GROUP_CREATE, id, 0);
    return id;
}

static uint64 remove(proc_t *p, uint64 id)
{
    int result = -1;
    spinlock_acquire(&registry_lock);
    for (int i = 0; i < AEGIS_CONTROL_GROUPS - 1; i++)
    {
        control_group_t *s = &groups[i];
        if (!s->live || s->group.id != id || s->pins) continue;
        spinlock_acquire(&s->group.lock);
        if (!s->group.pages && !s->group.processes)
        {
            s->live = false;
            result = 0;
        }
        spinlock_release(&s->group.lock);
        break;
    }
    spinlock_release(&registry_lock);
    if (result == 0) agent_record(p, AGENT_GROUP_REMOVE, id, 0);
    return result;
}

static uint64 audit(proc_t *p, uint64 address)
{
    aegis_audit_request_t request;
    if (uvm_copyin(p->pgtbl, (uint64)&request, address, sizeof(request)) ||
        request.capacity > AEGIS_CONTROL_AUDIT_BATCH) return (uint64)-1;
    agent_event_t events[AEGIS_CONTROL_AUDIT_BATCH];
    uint64 lost;
    uint32 count = agent_audit_read(request.after, events, request.capacity, &lost);
    if (count && uvm_copyout(p->pgtbl, request.events, (uint64)events, count * sizeof(events[0])))
        return (uint64)-1;
    request.count = count;
    request.lost = lost;
    // 读取不消费环；任何copyout失败都允许调用者以同一游标重试。
    return uvm_copyout(p->pgtbl, address, (uint64)&request, sizeof(request)) ? (uint64)-1 : 0;
}

uint64 agent_control(uint64 command, uint64 value, uint64 argument)
{
    proc_t *p = myproc();
    assert(p && p->agent && intr_get() && !mycpu()->noff, "agent control: invalid context");
    if (command > AEGIS_READ_AUDIT) return (uint64)-1;
    bool manager = proc_is_manager();
    if (command != AEGIS_STATUS && !manager) return denied(p);
    if (command == AEGIS_STATUS && value && value != p->agent->id && !manager)
        return denied(p);
    if (command == AEGIS_CREATE) return create(p, value);
    if (command == AEGIS_REMOVE) return remove(p, value);
    if (command == AEGIS_READ_AUDIT) return audit(p, value);
    if (!value && command != AEGIS_STATUS) return (uint64)-1;
    agent_group_t *g = pin(value ? value : p->agent->id);
    if (!g) return (uint64)-1;
    uint64 result = (uint64)-1;
    if (command == AEGIS_STATUS)
    {
        agent_stats_t s;
        agent_snapshot(g, &s);
        aegis_status_t out = { AEGIS_CONTROL_VERSION, s.id, s.page_limit, s.pages, s.peak_pages,
            s.process_limit, s.processes, s.syscall_mask, s.quota_denied,
            s.capability_denied, s.allocation_failed };
        unpin(g);
        return uvm_copyout(p->pgtbl, argument, (uint64)&out, sizeof(out)) ? (uint64)-1 : 0;
    }
    if (command == AEGIS_RESTRICT)
    {
        aegis_limits_t limits;
        if (!uvm_copyin(p->pgtbl, (uint64)&limits, argument, sizeof(limits)))
            result = agent_restrict(g, limits.page_limit, limits.process_limit, limits.syscall_mask);
        if (result == 0) agent_record(p, AGENT_POLICY_UPDATE, g->id, 0);
    }
    if (command == AEGIS_SPAWN)
    {
        agent_stats_t source, target;
        agent_snapshot(p->agent, &source);
        agent_snapshot(g, &target);
        if (!(target.syscall_mask & ~source.syscall_mask) && agent_allowed(p, SYS_fork))
            result = proc_fork_to_group(g);
    }
    unpin(g);
    return result;
}
#endif
