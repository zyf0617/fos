#pragma once

// proc.c: 资源所有权、复制及第一个进程初始化

pgtbl_t proc_pgtbl_init(uint64 trapframe);
void proc_make_first();

void proc_return(void) __attribute__((noreturn));
#ifdef LAB4_TEST
void proc_self_test(void);
#endif

// 仅准备资源；调用者独占src/dst，dst全零。成功后仍须设置内核栈/上下文。
int proc_clone_resources(proc_t *dst, const proc_t *src, int pid);
// 仅释放已停止、未绑定cpu.proc的资源；内核栈由运行层持有。
void proc_release_resources(proc_t *p);
#ifdef LAB5_TEST
void proc_clone_self_test(void);
#endif

#if LAB6
void proc_init(void);
proc_t *proc_alloc(void);
void proc_free(proc_t *p);
void proc_publish_first(proc_t *p);
void proc_first_return(void) __attribute__((noreturn));
void proc_scheduler(void) __attribute__((noreturn));
void proc_sched(void);
void proc_sleep(void *channel, spinlock_t *lock);
void proc_wakeup(void *channel);
void proc_try_wakeup(proc_t *p);
void proc_reparent(proc_t *p);
#endif
#if PROC_LIFECYCLE
void proc_lifecycle_run(proc_t *initial);
#endif
#if PROC_LIFECYCLE || LAB6
uint64 proc_fork(void);
uint64 proc_wait(uint64 status);
void proc_yield(void);
void proc_exit(uint64 status) __attribute__((noreturn));
#endif

#if PROC_PREEMPT
void proc_timer_tick(void);
#endif

#if AGENT_SCHED
uint64 proc_agentctl(uint64 command, uint64 value, uint64 argument);
#endif

#ifdef LAB6_TESTING
uint64 proc_test_command(uint64 command, uint64 argument);
void proc_test_preempt(bool kernel);
void proc_test_lock_wait(void);
#endif

#if AGENT_SCHED || AEGIS_CONTROL
struct agent_group;
int proc_clone_resources_to_group(proc_t *dst, const proc_t *src, int pid, struct agent_group *group);
#endif
#if AEGIS_CONTROL
bool proc_is_manager(void);
uint64 proc_fork_to_group(struct agent_group *group);
#endif
