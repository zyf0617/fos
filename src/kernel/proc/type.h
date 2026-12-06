#pragma once
#include "../arch/type.h"

#if LAB6
#define N_PROC 32
#define PROC_SLOTS N_PROC
#elif PROC_LIFECYCLE
#define PROC_SLOTS 4
#else
#define PROC_SLOTS 1
#endif

// 同优先级的上下文
typedef struct context
{
    uint64 ra; // 返回地址
    uint64 sp; // 栈指针

    // callee-saved通用寄存器
    uint64 s0;
    uint64 s1;
    uint64 s2;
    uint64 s3;
    uint64 s4;
    uint64 s5;
    uint64 s6;
    uint64 s7;
    uint64 s8;
    uint64 s9;
    uint64 s10;
    uint64 s11;
} context_t;

// 跨优先级的上下文
typedef struct trapframe
{
    /*   0 */ uint64 user_to_kern_satp;        // kernel page table
    /*   8 */ uint64 user_to_kern_sp;          // top of process's kernel stack
    /*  16 */ uint64 user_to_kern_trapvector;  // usertrap()
    /*  24 */ uint64 user_to_kern_epc;         // saved user program counter
    /*  32 */ uint64 user_to_kern_hartid;      // saved kernel tp

    // 全部通用寄存器
    /*  40 */ uint64 ra;
    /*  48 */ uint64 sp;
    /*  56 */ uint64 gp;
    /*  64 */ uint64 tp;
    /*  72 */ uint64 t0;
    /*  80 */ uint64 t1;
    /*  88 */ uint64 t2;
    /*  96 */ uint64 s0;
    /* 104 */ uint64 s1;
    /* 112 */ uint64 a0;
    /* 120 */ uint64 a1;
    /* 128 */ uint64 a2;
    /* 136 */ uint64 a3;
    /* 144 */ uint64 a4;
    /* 152 */ uint64 a5;
    /* 160 */ uint64 a6;
    /* 168 */ uint64 a7;
    /* 176 */ uint64 s2;
    /* 184 */ uint64 s3;
    /* 192 */ uint64 s4;
    /* 200 */ uint64 s5;
    /* 208 */ uint64 s6;
    /* 216 */ uint64 s7;
    /* 224 */ uint64 s8;
    /* 232 */ uint64 s9;
    /* 240 */ uint64 s10;
    /* 248 */ uint64 s11;
    /* 256 */ uint64 t3;
    /* 264 */ uint64 t4;
    /* 272 */ uint64 t5;
    /* 280 */ uint64 t6;
} trapframe_t;

// 外部结构体
typedef uint64 *pgtbl_t;
typedef struct mmap_region mmap_region_t;
struct agent_group;

// 进程
typedef struct proc
{
    int pid; // 标识符
    struct agent_group *agent; // NULL保持普通进程语义
    uint64 agent_pages;        // 本成员已收费的用户数据页

    pgtbl_t pgtbl;       // 用户态页表
    uint64 heap_top;     // 用户堆顶(以字节为单位)
    mmap_region_t *mmap;
    uint64 ustack_npage; // 用户栈占用的页面数量
    trapframe_t *tf;     // 用户态内核态切换时的运行环境暂存空间

    uint64 kstack;       // 内核栈的虚拟地址
    context_t ctx;       // 内核态进程上下文
} proc_t;

_Static_assert(sizeof(context_t) == 112, "swtch context ABI");
_Static_assert(sizeof(trapframe_t) == 288, "trampoline trapframe ABI");
_Static_assert(__builtin_offsetof(trapframe_t, a0) == 112, "trampoline a0 ABI");
_Static_assert(__builtin_offsetof(trapframe_t, t6) == 280, "trampoline t6 ABI");
