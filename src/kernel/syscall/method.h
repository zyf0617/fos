#pragma once

typedef struct file file_t;

void syscall(void);
uint64 arg_raw(int index);
void arg_uint32(int index, uint32 *value);
void arg_uint64(int index, uint64 *value);
int arg_str(int index, char *buffer, int maxlen);
#if LAB9
int arg_fd(int index, uint32 *pfd, file_t **pfile);
#endif

uint64 sys_helloworld(void);
uint64 sys_copyin(void);
uint64 sys_copyout(void);
uint64 sys_copyinstr(void);
uint64 sys_brk(void);
uint64 sys_mmap(void);
uint64 sys_munmap(void);
uint64 sys_printf(void);
#if LAB7 && !LAB9
uint64 sys_alloc_block(void);
uint64 sys_free_block(void);
uint64 sys_alloc_inode(void);
uint64 sys_free_inode(void);
uint64 sys_show_bitmap(void);
uint64 sys_get_block(void);
uint64 sys_read_block(void);
uint64 sys_write_block(void);
uint64 sys_put_block(void);
uint64 sys_show_buffer(void);
uint64 sys_flush_buffer(void);
#endif
#if LAB9
uint64 sys_exec(void);
uint64 sys_open(void);
uint64 sys_close(void);
uint64 sys_read(void);
uint64 sys_write(void);
uint64 sys_lseek(void);
uint64 sys_dup(void);
uint64 sys_fstat(void);
uint64 sys_get_dentries(void);
uint64 sys_mkdir(void);
uint64 sys_chdir(void);
uint64 sys_print_cwd(void);
uint64 sys_link(void);
uint64 sys_unlink(void);
#endif
