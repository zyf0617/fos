#include "mod.h"
#include "../trap/mod.h"
#include "../agent/mod.h"
#if LAB6

enum proc_state { UNUSED, EMBRYO, SLEEPING, RUNNABLE, RUNNING, ZOMBIE };
typedef struct proc_slot {
    spinlock_t lk;
    enum proc_state state;
    int pid, exit_code;
    struct proc_slot *parent;
    void *sleep_space;
    proc_t proc;
#if AEGIS_CONTROL
    bool manager;
#endif
#ifdef LAB6_TESTING
    int fail_after, last_hart;
#endif
} proc_slot_t;

static proc_slot_t proc_list[PROC_SLOTS];
static spinlock_t pid_lock, wait_lock;
static int global_pid;
static proc_slot_t *proczero;
#if LAB6_REAPER
// wait_lock串行化父子关系与提示消费；原子快路径避免空闲时反复扫描。
static uint32 orphan_reap_pending;
#if defined(LAB6_TESTING) && LAB4_SCENARIO == 12
static uint32 reaper_kernel_before, reaper_user_before, reaper_nodes_before;
static bool reaper_empty_reported;
static void reaper_empty_test(void);
#endif

static void reap_orphans(void)
{
    if (!__atomic_load_n(&orphan_reap_pending, __ATOMIC_ACQUIRE)) return;
    assert(myproc() == NULL && mycpu()->noff == 0, "reaper: not on scheduler stack");
    spinlock_acquire(&wait_lock);
    if (__atomic_load_n(&orphan_reap_pending, __ATOMIC_RELAXED)) {
        __atomic_store_n(&orphan_reap_pending, 0, __ATOMIC_RELAXED);
        for (int i = 0; i < PROC_SLOTS; i++) {
            proc_slot_t *s = &proc_list[i];
            // parent只在wait_lock下读写；存活父进程保留独占wait权。
            if (s->parent) continue;
            spinlock_acquire(&s->lk);
            // 退出者跨swtch交回槽锁后，scheduler才会清空cpu.proc并解锁。
            if (s->state == ZOMBIE) proc_free(&s->proc);
            spinlock_release(&s->lk);
        }
#if defined(LAB6_TESTING) && LAB4_SCENARIO == 12
        reaper_empty_test();
#endif
    }
    spinlock_release(&wait_lock);
}
#endif
#ifdef LAB6_TESTING
static sleeplock_t test_lock;
static uint64 scheduled_harts, user_preemptions, kernel_preemptions, migrations, lock_waits;
#endif
extern void swtch(context_t *, context_t *);

static proc_slot_t *slot_of(proc_t *p)
{
    for (int i = 0; i < PROC_SLOTS; i++)
        if (&proc_list[i].proc == p) return &proc_list[i];
    panic("process: invalid slot");
    __builtin_unreachable();
}

void proc_init(void)
{
    // 不清零cpus：启动路径可能已使用push_off记账。
    spinlock_init(&pid_lock, "pid");
    spinlock_init(&wait_lock, "wait");
    global_pid = 1;
#ifdef LAB6_TESTING
    sleeplock_init(&test_lock, "test");
#endif
    for (int i = 0; i < PROC_SLOTS; i++)
        spinlock_init(&proc_list[i].lk, "proc");
#if LAB6_REAPER && defined(LAB6_TESTING) && LAB4_SCENARIO == 12
    reaper_kernel_before = pmem_available(true);
    reaper_user_before = pmem_available(false);
    reaper_nodes_before = mmap_available();
#endif
}

#if LAB6_REAPER && defined(LAB6_TESTING) && LAB4_SCENARIO == 12
static void reaper_empty_test(void)
{
    if (proczero || reaper_empty_reported) return;
    for (int i = 0; i < PROC_SLOTS; i++) {
        spinlock_acquire(&proc_list[i].lk);
        bool empty = proc_list[i].state == UNUSED;
        spinlock_release(&proc_list[i].lk);
        if (!empty) return;
    }
    assert(pmem_available(true) == reaper_kernel_before &&
           pmem_available(false) == reaper_user_before &&
           mmap_available() == reaper_nodes_before, "reaper: last user leaked resources");
#if AEGIS
    agent_boot_check();
#endif
    reaper_empty_reported = true;
    printf("lab-6 reaper empty/resource recovery PASS\n");
}
#endif

proc_t *proc_alloc(void)
{
    for (int i = 0; i < PROC_SLOTS; i++)
    {
        proc_slot_t *s = &proc_list[i];
        spinlock_acquire(&s->lk);
        if (s->state != UNUSED) { spinlock_release(&s->lk); continue; }
        spinlock_acquire(&pid_lock);
        if (global_pid == 0x7fffffff)
        {
            spinlock_release(&pid_lock);
            spinlock_release(&s->lk);
            return NULL;
        }
        s->pid = global_pid++;
        spinlock_release(&pid_lock);
        s->state = EMBRYO;
#if AEGIS_CONTROL
        s->manager = false;
#endif
#ifdef LAB6_TESTING
        s->fail_after = s->last_hart = -1;
#endif
        return &s->proc; // 保留全零资源对象，资源构造失败可统一回滚。
    }
    return NULL;
}

void proc_free(proc_t *p)
{
    proc_slot_t *s = slot_of(p);
    assert(spinlock_holding(&s->lk) && (s->state == ZOMBIE || s->state == EMBRYO),
           "proc_free: invalid state/lock");
    proc_release_resources(p);
    s->pid = s->exit_code = 0;
    if (s->state == ZOMBIE)
    {
        assert(spinlock_holding(&wait_lock), "proc_free: missing wait lock");
        s->parent = NULL;
    }
    s->sleep_space = NULL;
    s->state = UNUSED;
}

static void publish(proc_slot_t *s)
{
    assert(spinlock_holding(&s->lk) && s->state == EMBRYO && s->proc.tf && s->proc.pgtbl,
           "process: incomplete publication");
    int i = s - proc_list;
    s->proc.pid = s->pid;
    s->proc.kstack = KSTACK(i);
    memset((void *)KSTACK(i), 0, PGSIZE);
    s->proc.ctx = (context_t){ .ra = (uint64)proc_return, .sp = KSTACK(i) + PGSIZE };
    s->state = RUNNABLE;
}

void proc_publish_first(proc_t *initial)
{
    proc_t *p = proc_alloc();
    assert(p != NULL, "process: no initial slot");
    proc_slot_t *s = slot_of(p);
    *p = *initial;
    memset(initial, 0, sizeof(*initial));
    proczero = s;
#if AEGIS_CONTROL
    s->manager = true;
#endif
    publish(s);
    assert(p->pid == 1, "process: first pid must be 1");
    spinlock_release(&s->lk);
}

void proc_sched(void)
{
    proc_slot_t *s = slot_of(myproc());
    assert(spinlock_holding(&s->lk) && mycpu()->noff == 1 &&
           !intr_get() && s->state != RUNNING, "proc_sched: lock/interrupt/state");
    int enabled = mycpu()->origin;
    swtch(&s->proc.ctx, &mycpu()->ctx);
    // 进程可能已迁移；不能向原hart的cpu_t写入记账。
    mycpu()->origin = enabled;
    assert(spinlock_holding(&s->lk) && mycpu()->noff == 1 &&
           s->state == RUNNING && myproc() == &s->proc, "proc_sched: invalid resume");
}

void proc_scheduler(void)
{
    cpu_t *c = mycpu();
    assert(c->noff == 0 && c->proc == NULL, "scheduler: invalid entry");
    printf("lab-6 scheduler hart=%d\n", mycpuid());
    for (;;)
    {
        intr_on();
#if LAB6_REAPER
        reap_orphans();
#endif
        for (int i = 0; i < PROC_SLOTS; i++)
        {
            proc_slot_t *s = &proc_list[i];
            spinlock_acquire(&s->lk);
            if (s->state == RUNNABLE)
            {
                s->state = RUNNING;
#ifdef LAB6_TESTING
                __sync_fetch_and_or(&scheduled_harts, 1ul << mycpuid());
                if (s->last_hart != -1 && s->last_hart != mycpuid())
                    __sync_fetch_and_add(&migrations, 1);
                s->last_hart = mycpuid();
#endif
                c->proc = &s->proc;
                swtch(&c->ctx, &s->proc.ctx);
                c->proc = NULL;
                assert(s->state != RUNNING && spinlock_holding(&s->lk),
                       "scheduler: invalid lock handoff");
            }
            spinlock_release(&s->lk);
        }
        // 不在开中断的检查和wfi之间建立睡眠窗口；定时中断保证空闲进展。
    }
}

void proc_first_return(void)
{
    proc_slot_t *s = slot_of(myproc());
    spinlock_release(&s->lk); // 接过scheduler跨swtch交付的锁。
    // fork复制代码后，执行该进程的hart也需要同步取指缓存。
    asm volatile("fence.i" ::: "memory");
    trap_user_return();
}

void proc_yield(void)
{
    proc_slot_t *s = slot_of(myproc());
    spinlock_acquire(&s->lk);
    assert(s->state == RUNNING, "yield: not running");
    s->state = RUNNABLE;
    proc_sched();
    spinlock_release(&s->lk);
}

void proc_sleep(void *channel, spinlock_t *lock)
{
    proc_slot_t *s = slot_of(myproc());
    assert(lock != &s->lk && spinlock_holding(lock), "sleep: missing condition lock");
    spinlock_acquire(&s->lk);
    spinlock_release(lock);
    s->sleep_space = channel;
    s->state = SLEEPING;
    proc_sched();
    s->sleep_space = NULL;
    spinlock_release(&s->lk);
    spinlock_acquire(lock);
}

void proc_wakeup(void *channel)
{
    proc_t *self = myproc();
    for (int i = 0; i < PROC_SLOTS; i++)
    {
        proc_slot_t *s = &proc_list[i];
        if (&s->proc == self) continue;
        spinlock_acquire(&s->lk);
        if (s->state == SLEEPING && s->sleep_space == channel) s->state = RUNNABLE;
        spinlock_release(&s->lk);
    }
}

void proc_try_wakeup(proc_t *p)
{
    assert(spinlock_holding(&wait_lock), "wakeup parent: missing wait lock");
    proc_slot_t *s = slot_of(p);
    spinlock_acquire(&s->lk);
    if (s->state == SLEEPING && s->sleep_space == s) s->state = RUNNABLE;
    spinlock_release(&s->lk);
}

static uint64 fork_into(struct agent_group *group)
{
    proc_slot_t *parent = slot_of(myproc());
    proc_t *child = proc_alloc();
    if (!child) return (uint64)-1;
    proc_slot_t *s = slot_of(child);
#ifdef LAB6_TESTING
    uint32 k = pmem_available(true), u = pmem_available(false), nodes = mmap_available();
    int inject = parent->fail_after;
    parent->fail_after = -1;
    pmem_test_fail_after(inject);
#endif
#if AEGIS_CONTROL
    int result = proc_clone_resources_to_group(child, &parent->proc, s->pid, group);
#else
    (void)group;
    int result = proc_clone_resources(child, &parent->proc, s->pid);
#endif
#ifdef LAB6_TESTING
    pmem_test_fail_after(-1);
    // 注入场景只有父进程分配资源，其余进程不运行分配路径。
    if (result && inject >= 0)
        assert(k == pmem_available(true) && u == pmem_available(false) && nodes == mmap_available(),
               "fork: injected allocation failure leaked resources");
#endif
    if (result)
    {
        proc_free(child);
        spinlock_release(&s->lk);
        return (uint64)-1;
    }
    // 等待锁的顺序必须早于进程锁；EMBRYO仍不可运行或被wait回收。
    spinlock_release(&s->lk);
    spinlock_acquire(&wait_lock);
    spinlock_acquire(&s->lk);
    s->parent = parent;
    int pid = s->pid;
    publish(s);
    spinlock_release(&s->lk);
    spinlock_release(&wait_lock);
    return pid;
}

uint64 proc_fork(void)
{
    return fork_into(myproc()->agent);
}
#if AEGIS_CONTROL
bool proc_is_manager(void) { return slot_of(myproc())->manager; }
uint64 proc_fork_to_group(struct agent_group *group)
{
    if (!proc_is_manager()) return (uint64)-1;
    return fork_into(group);
}
#endif

void proc_reparent(proc_t *p)
{
    assert(spinlock_holding(&wait_lock), "reparent: missing wait lock");
    proc_slot_t *parent = slot_of(p);
    for (int i = 0; i < PROC_SLOTS; i++)
        if (proc_list[i].parent == parent)
        {
            proc_list[i].parent = proczero;
#if LAB6_REAPER
            if (!proczero)
                __atomic_store_n(&orphan_reap_pending, 1, __ATOMIC_RELEASE);
#endif
            if (proczero && proczero != parent) proc_try_wakeup(&proczero->proc);
        }
}

void proc_exit(uint64 code)
{
    proc_slot_t *s = slot_of(myproc());
#if AEGIS
    agent_record(&s->proc, AGENT_PROCESS_EXIT, 0, 0);
#endif
    spinlock_acquire(&wait_lock);
#if LAB6_REAPER
    // 不让后续孤儿指向即将回收、可能复用为普通进程的PID1槽。
    if (s == proczero) proczero = NULL;
#endif
    proc_reparent(&s->proc);
    if (s->parent) proc_try_wakeup(&s->parent->proc);
    spinlock_acquire(&s->lk);
    s->exit_code = (int)code;
    s->state = ZOMBIE;
#if LAB6_REAPER
    if (!s->parent)
        __atomic_store_n(&orphan_reap_pending, 1, __ATOMIC_RELEASE);
#endif
    spinlock_release(&wait_lock);
    proc_sched();
    panic("exit: zombie resumed");
    __builtin_unreachable();
}

uint64 proc_wait(uint64 address)
{
    proc_slot_t *parent = slot_of(myproc());
    spinlock_acquire(&wait_lock);
    for (;;)
    {
        bool children = false;
        for (int i = 0; i < PROC_SLOTS; i++)
        {
            proc_slot_t *s = &proc_list[i];
            if (s->parent != parent || s == proczero) continue;
            spinlock_acquire(&s->lk);
            children = true;
            if (s->state == ZOMBIE)
            {
                int pid = s->pid;
                if (address && uvm_copyout(parent->proc.pgtbl, address,
                                           (uint64)&s->exit_code, sizeof(int)))
                {
                    spinlock_release(&s->lk);
                    spinlock_release(&wait_lock);
                    return (uint64)-1;
                }
                proc_free(&s->proc);
                spinlock_release(&s->lk);
                spinlock_release(&wait_lock);
                return pid;
            }
            spinlock_release(&s->lk);
        }
        if (!children) { spinlock_release(&wait_lock); return (uint64)-1; }
        proc_sleep(parent, &wait_lock);
    }
}

#ifdef LAB6_TESTING
void proc_test_preempt(bool kernel)
{
    if (kernel) __sync_fetch_and_add(&kernel_preemptions, 1);
    else __sync_fetch_and_add(&user_preemptions, 1);
}

void proc_test_lock_wait(void) { __sync_fetch_and_add(&lock_waits, 1); }

uint64 proc_test_command(uint64 command, uint64 argument)
{
    if (command == 0) return timer_get_ticks();
    if (command == 1)
        return ((uint64)pmem_available(true) << 40) |
               ((uint64)pmem_available(false) << 16) | mmap_available();
    if (command == 2) { slot_of(myproc())->fail_after = (int)argument; return 0; }
    if (command == 3)
    {
        // 若其他进程持有此锁，holding必须返回false。
        assert(!sleeplock_holding(&test_lock), "test: wrong sleep lock owner");
        sleeplock_acquire(&test_lock);
        assert(sleeplock_holding(&test_lock), "test: sleep lock not held");
        timer_wait(2);
        sleeplock_release(&test_lock);
        assert(!sleeplock_holding(&test_lock), "test: released sleep lock held");
        return 0;
    }
    if (command == 4)
    {
        uint64 end = r_time() + 4 * TIMER_INTERVAL;
        while (r_time() < end) asm volatile("" ::: "memory");
        assert(intr_get() && mycpu()->noff == 0, "test: kernel resume interrupt state");
        return 0;
    }
    if (command == 5)
    {
        printf("lab-6 stats harts=%x user-preempt=%d kernel-preempt=%d migrations=%d lock-waits=%d\n",
               (uint32)scheduled_harts, (int)user_preemptions, (int)kernel_preemptions,
               (int)migrations, (int)lock_waits);
        return 0;
    }
    if (command == 6)
    {
        int zombies = 0;
        for (int i = 0; i < PROC_SLOTS; i++)
        {
            spinlock_acquire(&proc_list[i].lk);
            if (proc_list[i].state == ZOMBIE) zombies++;
            spinlock_release(&proc_list[i].lk);
        }
        return zombies;
    }
    return (uint64)-1;
}
#endif
#endif
