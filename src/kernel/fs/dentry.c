#include "mod.h"
#include "../lib/mod.h"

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

// 逐级解析绝对路径；find_parent_inode 为 true 时返回父目录 inode 并通过 name 输出末级名称
static inode_t *__path_to_inode(char *path, char *name, bool find_parent_inode)
{
    if (path == NULL || path[0] == '\0')
        return NULL;

    inode_t *ip = inode_get(ROOT_INODE);
    inode_t *next;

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
        next = inode_get(next_inum);
        ip = next;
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
#endif
