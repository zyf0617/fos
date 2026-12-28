#pragma once
#if LAB9
#define SYS_brk          1
#define SYS_mmap         2
#define SYS_munmap       3
#define SYS_fork         4
#define SYS_wait         5
#define SYS_exit         6
#define SYS_sleep        7
#define SYS_getpid       8
#define SYS_exec         9
#define SYS_open         10
#define SYS_close        11
#define SYS_read         12
#define SYS_write        13
#define SYS_lseek        14
#define SYS_dup          15
#define SYS_fstat        16
#define SYS_get_dentries 17
#define SYS_mkdir        18
#define SYS_chdir        19
#define SYS_print_cwd    20
#define SYS_link         21
#define SYS_unlink       22
#define SYS_MAX_NUM      22
#elif LAB6
#define SYS_brk          1
#define SYS_mmap         2
#define SYS_munmap       3
#define SYS_print_str    4
#define SYS_print_int    5
#define SYS_getpid       6
#define SYS_fork         7
#define SYS_wait         8
#define SYS_exit         9
#define SYS_sleep        10
#if LAB7
#define SYS_alloc_block  11
#define SYS_free_block   12
#define SYS_alloc_inode  13
#define SYS_free_inode   14
#define SYS_show_bitmap  15
#define SYS_get_block    16
#define SYS_read_block   17
#define SYS_write_block  18
#define SYS_put_block    19
#define SYS_show_buffer  20
#define SYS_flush_buffer 21
#define SYS_MAX_NUM      21
#else
#define SYS_MAX_NUM      10
#endif
#else
#define SYS_helloworld   0
#define SYS_copyin       1
#define SYS_copyout      2
#define SYS_copyinstr    3
#define SYS_brk          4
#define SYS_mmap         5
#define SYS_munmap       6
#define SYS_printf       7
#define SYS_MAX_NUM      7
#endif
