#include "help.h"
#include "sys.h"

// 内存管理系统调用（1–3）
uint64 sys_brk(uint64 new_heap_top) { return syscall(SYS_brk, new_heap_top); }
uint64 sys_mmap(uint64 start, uint32 len) { return syscall(SYS_mmap, start, len); }
uint64 sys_munmap(uint64 start, uint32 len) { return syscall(SYS_munmap, start, len); }

// 进程管理系统调用（4–9）
uint32 sys_fork(void) { return (uint32)syscall(SYS_fork); }
uint32 sys_wait(uint32 *exit_state) { return (uint32)syscall(SYS_wait, exit_state); }
void sys_exit(uint32 exit_state) { syscall(SYS_exit, exit_state); }
uint32 sys_sleep(uint32 ntick) { return (uint32)syscall(SYS_sleep, ntick); }
uint32 sys_getpid(void) { return (uint32)syscall(SYS_getpid); }
uint32 sys_exec(char *path, char **argv) { return (uint32)syscall(SYS_exec, path, argv); }

// 文件与目录系统调用（10–22）
uint32 sys_open(char *path, uint32 open_mode) { return (uint32)syscall(SYS_open, path, open_mode); }
uint32 sys_close(uint32 fd) { return (uint32)syscall(SYS_close, fd); }
uint32 sys_read(uint32 fd, uint32 len, void *addr) { return (uint32)syscall(SYS_read, fd, len, addr); }
uint32 sys_write(uint32 fd, uint32 len, void *addr) { return (uint32)syscall(SYS_write, fd, len, addr); }
uint32 sys_lseek(uint32 fd, uint32 offset, uint32 flag) { return (uint32)syscall(SYS_lseek, fd, offset, flag); }
uint32 sys_dup(uint32 fd) { return (uint32)syscall(SYS_dup, fd); }
uint32 sys_fstat(uint32 fd, file_stat_t *stat) { return (uint32)syscall(SYS_fstat, fd, stat); }
uint32 sys_get_dentries(uint32 fd, dentry_t *buf, uint32 buf_len) { return (uint32)syscall(SYS_get_dentries, fd, buf, buf_len); }
uint32 sys_mkdir(char *path) { return (uint32)syscall(SYS_mkdir, path); }
uint32 sys_chdir(char *new_path) { return (uint32)syscall(SYS_chdir, new_path); }
uint32 sys_print_cwd(void) { return (uint32)syscall(SYS_print_cwd); }
uint32 sys_link(char *old_path, char *new_path) { return (uint32)syscall(SYS_link, old_path, new_path); }
uint32 sys_unlink(char *path) { return (uint32)syscall(SYS_unlink, path); }
