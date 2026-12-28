#include "mod.h"
#include "../trap/mod.h"

#if LAB9
// 将 ELF 段数据 [seg_start, seg_start + len) 读入已映射的用户页，失败返回 -1
static int load_segment(inode_t *ip, pgtbl_t pgtbl,
    uint64 seg_start, uint64 va_start, uint32 len)
{
    assert(va_start % PGSIZE == 0, "load_segment: va aligned!");

    for (uint32 read_len = 0; read_len < len; read_len += PGSIZE) {
        pte_t *pte = vm_getpte(pgtbl, va_start + read_len, false);
        assert(pte != NULL && (*pte & PTE_V), "load_segment: missing pte!");
        uint64 pa = PTE_TO_PA(*pte);
        assert(pa != 0, "load_segment: invalid pa!");

        uint32 cut_len = MIN(len - read_len, (uint32)PGSIZE);
        if (inode_read_data(ip, (uint32)seg_start + read_len, cut_len, (void *)pa, false) != cut_len)
            return -1;
    }
    return 0;
}

// 解析并校验所有 PT_LOAD 段，按段权限映射并载入新页表，失败返回 0
static uint64 prepare_heap(pgtbl_t new_pgtbl, inode_t *ip, elf_header_t *eh)
{
    program_header_t ph;
    uint64 old_heap_top = USER_BASE;

    if (eh->ph_ent_size != sizeof(ph))
        return 0;

    for (uint32 i = 0; i < eh->ph_ent_num; i++) {
        uint32 off = (uint32)eh->ph_off + i * sizeof(ph);
        if (inode_read_data(ip, off, sizeof(ph), &ph, false) != sizeof(ph))
            return 0;

        if (ph.type != ELF_PROG_LOAD)
            continue;

        if (ph.mem_size < ph.file_size)
            return 0;
        if (ph.va + ph.mem_size < ph.va)
            return 0;
        if (ph.va < USER_BASE || ph.va >= MMAP_BEGIN || ph.va + ph.mem_size > MMAP_BEGIN)
            return 0;
        if (ph.va % PGSIZE != 0)
            return 0;
        if (ph.mem_size > 0xfffffffful)
            return 0;
        if (ph.off > ip->disk_info.size || ph.file_size > ip->disk_info.size - ph.off)
            return 0;

        // 若段间存在页空洞，直接从 ph.va 继续按段权限映射
        if (ph.va < old_heap_top)
            return 0;

        int perm = 0;
        if (ph.flags & ELF_PROG_FLAG_READ)
            perm |= PTE_R;
        if (ph.flags & ELF_PROG_FLAG_WRITE)
            perm |= PTE_W;
        if (ph.flags & ELF_PROG_FLAG_EXEC)
            perm |= PTE_X;
        if (!(perm & (PTE_R | PTE_X)))
            perm |= PTE_R;
        if ((perm & PTE_W) && !(perm & PTE_R))
            perm |= PTE_R;

        uint64 seg_end = ph.va + ph.mem_size;
        uint64 grow_top = uvm_heap_grow(new_pgtbl, ph.va, (uint32)ph.mem_size, perm);
        if (grow_top != seg_end)
            return 0;

        if (ph.file_size > 0 && load_segment(ip, new_pgtbl, ph.off, ph.va, (uint32)ph.file_size) != 0)
            return 0;

        old_heap_top = ALIGN_UP(seg_end, PGSIZE);
    }

    if (old_heap_top < USER_HEAP_BASE)
        old_heap_top = USER_HEAP_BASE;
    return old_heap_top;
}

// 分配单页用户栈并按 16 字节对齐压入 argv 字符串及指针数组，返回栈顶 sp 或 0
static uint64 prepare_stack(pgtbl_t new_pgtbl, char **argv, int *arg_count)
{
    uint64 sp = TRAPFRAME;
    uint64 sp_base = TRAPFRAME - PGSIZE;
    uint64 sp_list[ELF_MAXARGS + 1];
    uint32 argc = 0;

    uint64 ustack_page = (uint64)pmem_alloc(false);
    if (ustack_page == 0)
        return 0;
    if (vm_mappages(new_pgtbl, sp_base, ustack_page, PGSIZE, PTE_R | PTE_W | PTE_U)) {
        pmem_free(ustack_page, false);
        return 0;
    }

    if (argv != NULL) {
        for (argc = 0; argv[argc] != NULL; argc++) {
            if (argc >= ELF_MAXARGS)
                return 0;

            uint32 arg_len = (uint32)strlen(argv[argc]) + 1;
            uint64 aligned = ALIGN_UP((uint64)arg_len, 16);
            if (sp - sp_base < aligned)
                return 0;
            sp -= aligned;

            if (uvm_copyout(new_pgtbl, sp, (uint64)argv[argc], arg_len))
                return 0;

            sp_list[argc] = sp;
        }
    }
    sp_list[argc] = 0;

    uint32 ptr_len = (argc + 1) * (uint32)sizeof(uint64);
    uint64 ptr_aligned = ALIGN_UP((uint64)ptr_len, 16);
    if (sp - sp_base < ptr_aligned)
        return 0;
    sp -= ptr_aligned;

    if (uvm_copyout(new_pgtbl, sp, (uint64)sp_list, ptr_len))
        return 0;

    *arg_count = (int)argc;
    return sp;
}

// 取路径 basename 作为进程名写入 p->name
static void set_proc_name(proc_t *p, const char *path)
{
    const char *base = path;
    for (const char *s = path; *s != '\0'; s++) {
        if (*s == '/')
            base = s + 1;
    }
    memset(p->name, 0, PROC_NAME_LEN);
    int len = strlen(base);
    if (len >= PROC_NAME_LEN)
        len = PROC_NAME_LEN - 1;
    if (len > 0)
        memmove(p->name, base, (uint32)len);
}

// 加载 ELF 可执行文件并在提交成功后替换当前进程地址空间与 trapframe，成功返回 argc，失败返回 -1
int proc_exec(char *path, char **argv)
{
    proc_t *p = myproc();
    inode_t *ip = NULL;
    trapframe_t *new_tf = NULL;
    pgtbl_t new_pgtbl = NULL;
    elf_header_t eh;
    int argc = 0;

    if (path == NULL || path[0] == '\0')
        return -1;

    new_tf = pmem_alloc(true);
    if (new_tf == NULL)
        goto failed;

    new_pgtbl = proc_pgtbl_init((uint64)new_tf);
    if (new_pgtbl == NULL)
        goto failed;

    ip = path_to_inode(path);
    if (ip == NULL)
        goto failed;

    inode_lock(ip);
    if (ip->disk_info.type != INODE_TYPE_DATA) {
        inode_unlock(ip);
        goto failed;
    }
    if (inode_read_data(ip, 0, sizeof(eh), &eh, false) != sizeof(eh) ||
        eh.magic != ELF_MAGIC) {
        inode_unlock(ip);
        goto failed;
    }

    uint64 new_heap_top = prepare_heap(new_pgtbl, ip, &eh);
    inode_unlock(ip);
    inode_put(ip);
    ip = NULL;

    if (new_heap_top == 0)
        goto failed;

    if (eh.entry < USER_BASE || eh.entry >= new_heap_top)
        goto failed;

    uint64 new_sp = prepare_stack(new_pgtbl, argv, &argc);
    if (new_sp == 0)
        goto failed;

    // 提交新地址空间与 trapframe，再释放旧资源
    pgtbl_t old_pgtbl = p->pgtbl;
    trapframe_t *old_tf = p->tf;
    mmap_region_t *old_mmap = p->mmap;

    memset(new_tf, 0, sizeof(*new_tf));
    new_tf->user_to_kern_epc = eh.entry;
    new_tf->sp = new_sp;
    new_tf->a0 = (uint64)argc;
    new_tf->a1 = new_sp;

    p->pgtbl = new_pgtbl;
    p->tf = new_tf;
    p->heap_top = new_heap_top;
    p->ustack_npage = 1;
    p->mmap = NULL;
    set_proc_name(p, path);

    asm volatile("fence.i" ::: "memory");

    uvm_destroy_pgtbl(old_pgtbl);
    pmem_free((uint64)old_tf, true);
    while (old_mmap != NULL) {
        mmap_region_t *node = old_mmap;
        old_mmap = node->next;
        mmap_region_free(node);
    }

    return argc;

failed:
    if (ip != NULL)
        inode_put(ip);
    if (new_pgtbl != NULL)
        uvm_destroy_pgtbl(new_pgtbl);
    if (new_tf != NULL)
        pmem_free((uint64)new_tf, true);
    return -1;
}
#endif
