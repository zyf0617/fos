#pragma once
#if LAB6
#define SYS_brk 1
#define SYS_mmap 2
#define SYS_munmap 3
#define SYS_print_str 4
#define SYS_print_int 5
#define SYS_getpid 6
#define SYS_fork 7
#define SYS_wait 8
#define SYS_exit 9
#define SYS_sleep 10
#define SYS_MAX_NUM 10
#else
#pragma once
#define SYS_helloworld 0
#define SYS_copyin 1
#define SYS_copyout 2
#define SYS_copyinstr 3
#define SYS_brk 4
#define SYS_mmap 5
#define SYS_munmap 6
#define SYS_printf 7
#define SYS_MAX_NUM 7

#endif
