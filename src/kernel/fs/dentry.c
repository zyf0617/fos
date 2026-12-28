#include "mod.h"
#include "../lib/mod.h"
#include "../mem/mod.h"

#if LAB8
// 约定目录 inode 仅使用 index[0] 单个块，size 记录有效目录项总字节数（允许删除后留空槽）

// 在目录 ip 中按文件名查找目录项，找到返回 inode 编号，否则返回 INVALID_INODE_NUM（调用者需持有 ip->slk）
uint32 dentry_search(inode_t *ip, char *name)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "dentry_search: slk");
    assert(ip->disk_info.type == INODE_TYPE_DIR, "dentry_search: not dir");
    if (ip->disk_info.index[0] == 0)
        return INVALID_INODE_NUM;

    buffer_t *buf = buffer_get(ip->disk_info.index[0]);
    dentry_t *de = (dentry_t *)buf->data;
    uint32 result = INVALID_INODE_NUM;

    for (uint32 i = 0; i < DENTRY_PER_BLOCK; i++) {
        if (de[i].name[0] != '\0' && strncmp(de[i].name, name, MAXLEN_FILENAME) == 0) {
            result = de[i].inode_num;
            break;
        }
    }

    buffer_put(buf);
    return result;
}

#if LAB9
// 在目录 ip 中按 inode 编号反查文件名（跳过 . 与 ..），返回名称长度或 (uint32)-1（调用者需持有 ip->slk）
uint32 dentry_search_2(inode_t *ip, uint32 inode_num, char *name)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "dentry_search_2: slk");
    assert(ip->disk_info.type == INODE_TYPE_DIR, "dentry_search_2: not dir");
    if (ip->disk_info.index[0] == 0)
        return (uint32)-1;

    buffer_t *buf = buffer_get(ip->disk_info.index[0]);
    dentry_t *de = (dentry_t *)buf->data;
    uint32 result = (uint32)-1;

    for (uint32 i = 0; i < DENTRY_PER_BLOCK; i++) {
        if (de[i].name[0] == '\0')
            continue;
        if (strncmp(de[i].name, ".", MAXLEN_FILENAME) == 0 ||
            strncmp(de[i].name, "..", MAXLEN_FILENAME) == 0)
            continue;
        if (de[i].inode_num == inode_num) {
            uint32 len = (uint32)strlen(de[i].name);
            memmove(name, de[i].name, len + 1);
            result = len;
            break;
        }
    }

    buffer_put(buf);
    return result;
}
#endif

// 在目录 ip 中插入新目录项，成功返回块内偏移量，重名或空间不足返回 (uint32)-1（调用者需持有 ip->slk）
uint32 dentry_create(inode_t *ip, uint32 inode_num, char *name)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "dentry_create: slk");
    assert(ip->disk_info.type == INODE_TYPE_DIR, "dentry_create: not dir");
    if (name == NULL || name[0] == '\0' || strlen(name) >= MAXLEN_FILENAME)
        return (uint32)-1;
    if (ip->disk_info.index[0] == 0)
        return (uint32)-1;

    buffer_t *buf = buffer_get(ip->disk_info.index[0]);
    dentry_t *de = (dentry_t *)buf->data;
    int empty = -1;

    for (uint32 i = 0; i < DENTRY_PER_BLOCK; i++) {
        if (de[i].name[0] != '\0') {
            if (strncmp(de[i].name, name, MAXLEN_FILENAME) == 0) {
                buffer_put(buf);
                return (uint32)-1;
            }
        } else if (empty < 0) {
            empty = (int)i;
        }
    }

    if (empty < 0) {
        buffer_put(buf);
        return (uint32)-1;
    }

    memset(&de[empty], 0, sizeof(dentry_t));
    memmove(de[empty].name, name, strlen(name) + 1);
    de[empty].inode_num = inode_num;
    buffer_write(buf);
    buffer_put(buf);

    ip->disk_info.size += sizeof(dentry_t);
    inode_rw(ip, true);
    return (uint32)empty * sizeof(dentry_t);
}

// 从目录 ip 删除指定目录项（保留 . 与 ..），返回原 inode 编号或 INVALID_INODE_NUM（调用者需持有 ip->slk）
uint32 dentry_delete(inode_t *ip, char *name)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "dentry_delete: slk");
    assert(ip->disk_info.type == INODE_TYPE_DIR, "dentry_delete: not dir");
    if (name == NULL || name[0] == '\0')
        return INVALID_INODE_NUM;
    if (strncmp(name, ".", MAXLEN_FILENAME) == 0 || strncmp(name, "..", MAXLEN_FILENAME) == 0)
        return INVALID_INODE_NUM;
    if (ip->disk_info.index[0] == 0)
        return INVALID_INODE_NUM;

    buffer_t *buf = buffer_get(ip->disk_info.index[0]);
    dentry_t *de = (dentry_t *)buf->data;
    uint32 result = INVALID_INODE_NUM;

    for (uint32 i = 0; i < DENTRY_PER_BLOCK; i++) {
        if (de[i].name[0] != '\0' && strncmp(de[i].name, name, MAXLEN_FILENAME) == 0) {
            result = de[i].inode_num;
            memset(&de[i], 0, sizeof(dentry_t));
            buffer_write(buf);
            break;
        }
    }
    buffer_put(buf);

    if (result != INVALID_INODE_NUM) {
        if (ip->disk_info.size >= sizeof(dentry_t))
            ip->disk_info.size -= sizeof(dentry_t);
        inode_rw(ip, true);
    }
    return result;
}

#if LAB9
// 将目录 ip 的所有有效目录项依次拷贝到 dst，返回写入字节数，失败返回 (uint32)-1（调用者需持有 ip->slk）
uint32 dentry_transmit(inode_t *ip, uint64 dst, uint32 len, bool is_user_dst)
{
    assert(ip != NULL && sleeplock_holding(&ip->slk), "dentry_transmit: slk");
    assert(ip->disk_info.type == INODE_TYPE_DIR, "dentry_transmit: not dir");
    if (ip->disk_info.index[0] == 0)
        return 0;

    buffer_t *buf = buffer_get(ip->disk_info.index[0]);
    dentry_t *de = (dentry_t *)buf->data;
    uint32 copied = 0;

    for (uint32 i = 0; i < DENTRY_PER_BLOCK; i++) {
        if (de[i].name[0] == '\0')
            continue;
        if (copied + sizeof(dentry_t) > len)
            break;
        if (is_user_dst) {
            if (uvm_copyout(myproc()->pgtbl, dst + copied, (uint64)&de[i], sizeof(dentry_t))) {
                buffer_put(buf);
                return (uint32)-1;
            }
        } else {
            memmove((void *)(dst + copied), &de[i], sizeof(dentry_t));
        }
        copied += sizeof(dentry_t);
    }

    buffer_put(buf);
    return copied;
}
#endif

void dentry_print(inode_t *ip)
{
    assert(sleeplock_holding(&ip->slk), "dentry_print: slk!");
    assert(ip->disk_info.type == INODE_TYPE_DIR, "dentry_print: not dir!");

    dentry_t *de;
    buffer_t *buf;

    if (ip->disk_info.index[0] == 0)
        panic("dentry_print: invalid index[0]!");

    printf("inode_num = %d, dentries:\n", ip->inode_num);

    buf = buffer_get(ip->disk_info.index[0]);
    for (de = (dentry_t *)(buf->data); de < (dentry_t *)(buf->data + BLOCK_SIZE); de++) {
        if (de->name[0] != 0) {
            printf("dentry: offset = %d, inode_num = %d, name = %s\n",
                (uint32)((uint8 *)de - buf->data), de->inode_num, de->name);
        }
    }
    buffer_put(buf);

    printf("\n");
}

// 从 path 提取下一段路径分量到 name，返回剩余路径指针；结束返回 NULL
static char *get_element(char *path, char *name)
{
    while (*path == '/')
        path++;

    if (*path == 0) {
        name[0] = 0;
        return NULL;
    }

    char *start = path;
    while (*path != '/' && *path != 0)
        path++;

    int len = (int)(path - start);
    len = MIN(len, MAXLEN_FILENAME - 1);

    memmove(name, start, len);
    name[len] = 0;

    while (*path == '/')
        path++;

    return path;
}

// 逐级解析绝对路径或相对 cwd 路径；find_parent_inode 为 true 时返回父目录 inode
static inode_t *__path_to_inode(char *path, char *name, bool find_parent_inode)
{
    if (path == NULL || path[0] == '\0')
        return NULL;

    inode_t *ip;
#if LAB9
    if (path[0] == '/')
        ip = inode_get(ROOT_INODE);
    else {
        proc_t *p = myproc();
        if (p == NULL || p->cwd == NULL)
            return NULL;
        ip = inode_dup(p->cwd);
    }
#else
    ip = inode_get(ROOT_INODE);
#endif

    while ((path = get_element(path, name)) != NULL) {
        inode_lock(ip);
        if (ip->disk_info.type != INODE_TYPE_DIR) {
            inode_unlock(ip);
            inode_put(ip);
            return NULL;
        }
        if (find_parent_inode && *path == '\0') {
            inode_unlock(ip);
            return ip;
        }
        uint32 next_inum = dentry_search(ip, name);
        inode_unlock(ip);
        inode_put(ip);
        if (next_inum == INVALID_INODE_NUM)
            return NULL;
        ip = inode_get(next_inum);
    }

    if (find_parent_inode) {
        inode_put(ip);
        return NULL;
    }
    return ip;
}

// 解析路径并返回目标 inode（带引用），失败返回 NULL
inode_t *path_to_inode(char *path)
{
    char name[MAXLEN_FILENAME];
    return __path_to_inode(path, name, false);
}

// 解析路径并返回父目录 inode，同时将末级名称写入 name，失败返回 NULL
inode_t *path_to_parent_inode(char *path, char *name)
{
    return __path_to_inode(path, name, true);
}

#if LAB9
// 沿 .. 反向回溯目录 inode 拼接绝对路径（从 path 尾部向前填充），返回起始偏移量或 (uint32)-1
uint32 inode_to_path(inode_t *ip, char *path, uint32 len)
{
    if (ip == NULL || path == NULL || len < 2)
        return (uint32)-1;

    uint32 pos = len - 1;
    path[pos] = '\0';

    inode_t *cur = inode_dup(ip);
    inode_lock(cur);
    if (cur->disk_info.type != INODE_TYPE_DIR) {
        inode_unlock(cur);
        inode_put(cur);
        return (uint32)-1;
    }
    if (cur->inode_num == ROOT_INODE) {
        inode_unlock(cur);
        inode_put(cur);
        pos--;
        path[pos] = '/';
        return pos;
    }

    char name[MAXLEN_FILENAME];
    while (cur->inode_num != ROOT_INODE) {
        uint32 child_inum = cur->inode_num;
        uint32 parent_inum = dentry_search(cur, "..");
        inode_unlock(cur);
        inode_put(cur);

        if (parent_inum == INVALID_INODE_NUM)
            return (uint32)-1;

        inode_t *parent = inode_get(parent_inum);
        inode_lock(parent);
        uint32 nlen = dentry_search_2(parent, child_inum, name);
        if (nlen == (uint32)-1 || pos < nlen + 1) {
            inode_unlock(parent);
            inode_put(parent);
            return (uint32)-1;
        }
        pos -= nlen;
        memmove(path + pos, name, nlen);
        pos--;
        path[pos] = '/';
        cur = parent;
    }

    inode_unlock(cur);
    inode_put(cur);
    return pos;
}

// 在路径对应父目录下创建新 inode 及目录项（目录自动创建 . 与 ..），失败返回 NULL
inode_t *path_create_inode(char *path, uint16 type, uint16 major, uint16 minor)
{
    char name[MAXLEN_FILENAME];
    inode_t *parent = path_to_parent_inode(path, name);
    if (parent == NULL)
        return NULL;
    if (strncmp(name, ".", MAXLEN_FILENAME) == 0 ||
        strncmp(name, "..", MAXLEN_FILENAME) == 0) {
        inode_put(parent);
        return NULL;
    }

    inode_lock(parent);
    if (parent->disk_info.type != INODE_TYPE_DIR ||
        dentry_search(parent, name) != INVALID_INODE_NUM) {
        inode_unlock(parent);
        inode_put(parent);
        return NULL;
    }

    inode_t *ip = inode_create(type, major, minor);
    inode_lock(ip);
    if (type == INODE_TYPE_DIR) {
        if (dentry_create(ip, ip->inode_num, ".") == (uint32)-1 ||
            dentry_create(ip, parent->inode_num, "..") == (uint32)-1) {
            ip->disk_info.nlink = 0;
            inode_rw(ip, true);
            inode_unlock(ip);
            inode_put(ip);
            inode_unlock(parent);
            inode_put(parent);
            return NULL;
        }
    }

    if (dentry_create(parent, ip->inode_num, name) == (uint32)-1) {
        ip->disk_info.nlink = 0;
        inode_rw(ip, true);
        inode_unlock(ip);
        inode_put(ip);
        inode_unlock(parent);
        inode_put(parent);
        return NULL;
    }

    inode_unlock(ip);
    inode_unlock(parent);
    inode_put(parent);
    return ip;
}

// 为非目录文件建立硬链接并递增 nlink，失败回滚并返回 (uint32)-1
uint32 path_link(char *old_path, char *new_path)
{
    inode_t *ip = path_to_inode(old_path);
    if (ip == NULL)
        return (uint32)-1;

    inode_lock(ip);
    if (ip->disk_info.type == INODE_TYPE_DIR) {
        inode_unlock(ip);
        inode_put(ip);
        return (uint32)-1;
    }
    ip->disk_info.nlink++;
    inode_rw(ip, true);
    uint32 target_inum = ip->inode_num;
    inode_unlock(ip);

    char name[MAXLEN_FILENAME];
    inode_t *parent = path_to_parent_inode(new_path, name);
    if (parent == NULL)
        goto rollback;

    inode_lock(parent);
    if (parent->disk_info.type != INODE_TYPE_DIR ||
        dentry_create(parent, target_inum, name) == (uint32)-1) {
        inode_unlock(parent);
        inode_put(parent);
        goto rollback;
    }
    inode_unlock(parent);
    inode_put(parent);
    inode_put(ip);
    return 0;

rollback:
    inode_lock(ip);
    ip->disk_info.nlink--;
    inode_rw(ip, true);
    inode_unlock(ip);
    inode_put(ip);
    return (uint32)-1;
}

// 检查目录是否仅包含 . 与 ..（调用者需持有 dir->slk）
static bool dir_is_empty(inode_t *dir)
{
    if (dir->disk_info.index[0] == 0)
        return true;
    buffer_t *buf = buffer_get(dir->disk_info.index[0]);
    dentry_t *de = (dentry_t *)buf->data;
    bool empty = true;
    for (uint32 i = 0; i < DENTRY_PER_BLOCK; i++) {
        if (de[i].name[0] == '\0')
            continue;
        if (strncmp(de[i].name, ".", MAXLEN_FILENAME) != 0 &&
            strncmp(de[i].name, "..", MAXLEN_FILENAME) != 0) {
            empty = false;
            break;
        }
    }
    buffer_put(buf);
    return empty;
}

// 删除路径对应的目录项并递减 nlink（拒绝非空目录与 . / ..）；归零后由 inode_put 回收
uint32 path_unlink(char *path)
{
    char name[MAXLEN_FILENAME];
    inode_t *parent = path_to_parent_inode(path, name);
    if (parent == NULL)
        return (uint32)-1;

    if (strncmp(name, ".", MAXLEN_FILENAME) == 0 ||
        strncmp(name, "..", MAXLEN_FILENAME) == 0) {
        inode_put(parent);
        return (uint32)-1;
    }

    inode_lock(parent);
    if (parent->disk_info.type != INODE_TYPE_DIR) {
        inode_unlock(parent);
        inode_put(parent);
        return (uint32)-1;
    }

    uint32 inum = dentry_search(parent, name);
    if (inum == INVALID_INODE_NUM) {
        inode_unlock(parent);
        inode_put(parent);
        return (uint32)-1;
    }

    inode_t *ip = inode_get(inum);
    inode_lock(ip);
    if (ip->disk_info.type == INODE_TYPE_DIR && !dir_is_empty(ip)) {
        inode_unlock(ip);
        inode_put(ip);
        inode_unlock(parent);
        inode_put(parent);
        return (uint32)-1;
    }

    dentry_delete(parent, name);
    if (ip->disk_info.nlink > 0)
        ip->disk_info.nlink--;
    inode_rw(ip, true);
    inode_unlock(ip);
    inode_unlock(parent);

    inode_put(ip);
    inode_put(parent);
    return 0;
}
#endif
#endif
