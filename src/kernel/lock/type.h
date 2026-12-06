#pragma once
#include "../arch/type.h"

/* 自旋锁 */
typedef struct spinlock
{
    int locked; // 是否上锁
    char *name; // 锁的名字
    int cpuid;  // 持有该锁的CPU
} spinlock_t;

#if LAB6
typedef struct sleeplock {
    spinlock_t lock;
    bool locked;
    int pid;
    const char *name;
} sleeplock_t;
#endif
