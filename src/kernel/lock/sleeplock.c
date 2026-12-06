#include "mod.h"
#include "../proc/mod.h"
#if LAB6
void sleeplock_init(sleeplock_t *lk, const char *name)
{
    spinlock_init(&lk->lock, "sleeplock");
    lk->locked = false;
    lk->pid = 0;
    lk->name = name;
}

bool sleeplock_holding(sleeplock_t *lk)
{
    spinlock_acquire(&lk->lock);
    proc_t *p = myproc();
    bool result = lk->locked && p && lk->pid == p->pid;
    spinlock_release(&lk->lock);
    return result;
}

void sleeplock_acquire(sleeplock_t *lk)
{
    assert(myproc() && mycpu()->noff == 0 && intr_get(), "sleeplock: invalid context");
    spinlock_acquire(&lk->lock);
    assert(!lk->locked || lk->pid != myproc()->pid, "sleeplock: recursive acquire");
    while (lk->locked) {
#ifdef LAB6_TESTING
        proc_test_lock_wait();
#endif
        proc_sleep(lk, &lk->lock);
    }
    lk->locked = true;
    lk->pid = myproc()->pid;
    spinlock_release(&lk->lock);
}

void sleeplock_release(sleeplock_t *lk)
{
    spinlock_acquire(&lk->lock);
    assert(lk->locked && myproc() && lk->pid == myproc()->pid, "sleeplock: not owner");
    lk->locked = false;
    lk->pid = 0;
    proc_wakeup(lk);
    spinlock_release(&lk->lock);
}
#endif
