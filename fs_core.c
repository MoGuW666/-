/*
 * 文件系统模拟器 - 核心实现
 * 模仿Ext2文件系统结构
 */

#include "fs.h"

/* ==================== 辅助函数实现 ==================== */

void print_error(const char *msg) {
    printf("\033[31m[错误] %s\033[0m\n", msg);
}

void print_success(const char *msg) {
    printf("\033[32m[成功] %s\033[0m\n", msg);
}

void print_info(const char *msg) {
    printf("\033[33m[信息] %s\033[0m\n", msg);
}

const char* get_type_string(unsigned char type) {
    switch(type) {
        case FILE_TYPE_FILE: return "文件";
        case FILE_TYPE_DIR:  return "目录";
        default:             return "未知";
    }
}

const char* get_perm_string(unsigned char perm, char *buf) {
    buf[0] = (perm & PERM_READ)  ? 'r' : '-';
    buf[1] = (perm & PERM_WRITE) ? 'w' : '-';
    buf[2] = (perm & PERM_EXEC)  ? 'x' : '-';
    buf[3] = '\0';
    return buf;
}

void format_size(unsigned int size, char *buf) {
    if (size < 1024) {
        sprintf(buf, "%u B", size);
    } else if (size < 1024 * 1024) {
        sprintf(buf, "%.1f KB", size / 1024.0);
    } else {
        sprintf(buf, "%.1f MB", size / (1024.0 * 1024.0));
    }
}

void format_time(time_t t, char *buf) {
    struct tm *tm_info = localtime(&t);
    strftime(buf, 32, "%Y-%m-%d %H:%M:%S", tm_info);
}

/* ==================== 位图操作实现 ==================== */

/* 设置位图中的某一位 */
static void bitmap_set(unsigned char *bitmap, int index) {
    bitmap[index / 8] |= (1 << (index % 8));
}

/* 清除位图中的某一位 */
static void bitmap_clear(unsigned char *bitmap, int index) {
    bitmap[index / 8] &= ~(1 << (index % 8));
}

/* 测试位图中的某一位 */
static int bitmap_get(unsigned char *bitmap, int index) {
    return (bitmap[index / 8] >> (index % 8)) & 1;
}

/* 分配一个数据块 */
int bitmap_alloc_block(FileSystem *fs) {
    for (int i = 0; i < TOTAL_BLOCKS; i++) {
        if (!bitmap_get(fs->block_bitmap, i)) {
            bitmap_set(fs->block_bitmap, i);
            fs->super_block.free_blocks--;
            fs->group_desc.free_blocks_count--;
            
            /* 初始化数据块 */
            memset(&fs->data_blocks[i], 0, sizeof(DataBlock));
            fs->data_blocks[i].next = BLOCK_EOF;
            
            return i;
        }
    }
    return -1;  /* 没有空闲块 */
}

/* 释放一个数据块 */
void bitmap_free_block(FileSystem *fs, int block_num) {
    if (block_num >= 0 && block_num < TOTAL_BLOCKS) {
        bitmap_clear(fs->block_bitmap, block_num);
        fs->super_block.free_blocks++;
        fs->group_desc.free_blocks_count++;
        memset(&fs->data_blocks[block_num], 0, sizeof(DataBlock));
    }
}

/* 分配一个inode */
int bitmap_alloc_inode(FileSystem *fs) {
    for (int i = 0; i < TOTAL_INODES; i++) {
        if (!bitmap_get(fs->inode_bitmap, i)) {
            bitmap_set(fs->inode_bitmap, i);
            fs->super_block.free_inodes--;
            fs->group_desc.free_inodes_count--;
            return i;
        }
    }
    return -1;  /* 没有空闲inode */
}

/* 释放一个inode */
void bitmap_free_inode(FileSystem *fs, int inode_num) {
    if (inode_num >= 0 && inode_num < TOTAL_INODES) {
        bitmap_clear(fs->inode_bitmap, inode_num);
        fs->super_block.free_inodes++;
        fs->group_desc.free_inodes_count++;
        memset(&fs->inode_table[inode_num], 0, sizeof(Inode));
    }
}

int bitmap_test_block(FileSystem *fs, int block_num) {
    return bitmap_get(fs->block_bitmap, block_num);
}

int bitmap_test_inode(FileSystem *fs, int inode_num) {
    return bitmap_get(fs->inode_bitmap, inode_num);
}

/* ==================== Inode操作实现 ==================== */

/* 创建新的inode */
int inode_create(FileSystem *fs, unsigned char type, unsigned char perm) {
    int inode_num = bitmap_alloc_inode(fs);
    if (inode_num < 0) {
        return -1;
    }
    
    Inode *inode = &fs->inode_table[inode_num];
    memset(inode, 0, sizeof(Inode));
    
    inode->type = type;
    inode->permission = perm;
    inode->size = 0;
    inode->create_time = time(NULL);
    inode->modify_time = inode->create_time;
    inode->access_time = inode->create_time;
    inode->blocks_count = 0;
    inode->links_count = 1;
    
    /* 初始化直接块指针 */
    for (int i = 0; i < DIRECT_BLOCKS; i++) {
        inode->direct[i] = BLOCK_EOF;
    }
    
    if (type == FILE_TYPE_DIR) {
        fs->group_desc.used_dirs_count++;
    }
    
    return inode_num;
}

/* 释放inode及其所有数据块 */
void inode_free(FileSystem *fs, int inode_num) {
    if (inode_num < 0 || inode_num >= TOTAL_INODES) return;
    
    Inode *inode = &fs->inode_table[inode_num];
    
    if (inode->type == FILE_TYPE_DIR) {
        fs->group_desc.used_dirs_count--;
    }
    
    /* 释放所有数据块 */
    block_free_chain(fs, inode_num);
    
    /* 释放inode */
    bitmap_free_inode(fs, inode_num);
}

Inode* inode_get(FileSystem *fs, int inode_num) {
    if (inode_num < 0 || inode_num >= TOTAL_INODES) {
        return NULL;
    }
    return &fs->inode_table[inode_num];
}

/* ==================== 数据块操作实现 ==================== */

/* 为文件分配一个新数据块 */
int block_alloc_for_file(FileSystem *fs, int inode_num) {
    Inode *inode = inode_get(fs, inode_num);
    if (!inode) return -1;
    
    int new_block = bitmap_alloc_block(fs);
    if (new_block < 0) return -1;
    
    /* 找到空闲的直接块指针 */
    for (int i = 0; i < DIRECT_BLOCKS; i++) {
        if (inode->direct[i] == BLOCK_EOF || inode->direct[i] == BLOCK_FREE) {
            inode->direct[i] = new_block;
            inode->blocks_count++;
            return new_block;
        }
    }
    
    /* 如果直接块指针都用完了，使用链表方式 */
    /* 找到最后一个数据块并链接 */
    if (inode->blocks_count > 0) {
        int last_block = inode->direct[DIRECT_BLOCKS - 1];
        while (fs->data_blocks[last_block].next != BLOCK_EOF) {
            last_block = fs->data_blocks[last_block].next;
        }
        fs->data_blocks[last_block].next = new_block;
        inode->blocks_count++;
        return new_block;
    }
    
    /* 回收刚分配的块 */
    bitmap_free_block(fs, new_block);
    return -1;
}

/* 释放文件的所有数据块 */
void block_free_chain(FileSystem *fs, int inode_num) {
    Inode *inode = inode_get(fs, inode_num);
    if (!inode) return;
    
    for (int i = 0; i < DIRECT_BLOCKS; i++) {
        if (inode->direct[i] != BLOCK_EOF && inode->direct[i] != BLOCK_FREE) {
            int block = inode->direct[i];
            
            /* 释放链表上的所有块 */
            while (block != BLOCK_EOF && block < TOTAL_BLOCKS) {
                int next = fs->data_blocks[block].next;
                bitmap_free_block(fs, block);
                block = next;
            }
            
            inode->direct[i] = BLOCK_EOF;
        }
    }
    
    inode->blocks_count = 0;
    inode->size = 0;
}

/* ==================== 目录操作实现 ==================== */

/* 向目录添加条目 */
int dir_add_entry(FileSystem *fs, int dir_inode, const char *name, int entry_inode) {
    Inode *inode = inode_get(fs, dir_inode);
    if (!inode || inode->type != FILE_TYPE_DIR) {
        return -1;
    }
    
    /* 检查文件名长度 */
    if (strlen(name) >= MAX_FILENAME) {
        return -1;
    }
    
    /* 检查是否已存在同名条目 */
    if (dir_find_entry(fs, dir_inode, name) >= 0) {
        return -1;
    }
    
    /* 遍历所有数据块寻找空位 */
    for (int i = 0; i < DIRECT_BLOCKS && inode->direct[i] != BLOCK_EOF; i++) {
        int block = inode->direct[i];
        
        while (block != BLOCK_EOF && block < TOTAL_BLOCKS) {
            DirEntry *entries = (DirEntry*)fs->data_blocks[block].data;
            int max_entries = (BLOCK_SIZE - 2) / sizeof(DirEntry);
            
            for (int j = 0; j < max_entries; j++) {
                if (entries[j].inode == 0 || entries[j].name[0] == '\0') {
                    entries[j].inode = entry_inode;
                    strncpy(entries[j].name, name, MAX_FILENAME - 1);
                    entries[j].name[MAX_FILENAME - 1] = '\0';
                    inode->modify_time = time(NULL);
                    return 0;
                }
            }
            
            block = fs->data_blocks[block].next;
        }
    }
    
    /* 需要分配新的数据块 */
    int new_block = block_alloc_for_file(fs, dir_inode);
    if (new_block < 0) {
        return -1;
    }
    
    DirEntry *entries = (DirEntry*)fs->data_blocks[new_block].data;
    entries[0].inode = entry_inode;
    strncpy(entries[0].name, name, MAX_FILENAME - 1);
    entries[0].name[MAX_FILENAME - 1] = '\0';
    
    inode->size += BLOCK_SIZE;
    inode->modify_time = time(NULL);
    
    return 0;
}

/* 从目录删除条目 */
int dir_remove_entry(FileSystem *fs, int dir_inode, const char *name) {
    Inode *inode = inode_get(fs, dir_inode);
    if (!inode || inode->type != FILE_TYPE_DIR) {
        return -1;
    }
    
    /* 不能删除 . 和 .. */
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return -1;
    }
    
    for (int i = 0; i < DIRECT_BLOCKS && inode->direct[i] != BLOCK_EOF; i++) {
        int block = inode->direct[i];
        
        while (block != BLOCK_EOF && block < TOTAL_BLOCKS) {
            DirEntry *entries = (DirEntry*)fs->data_blocks[block].data;
            int max_entries = (BLOCK_SIZE - 2) / sizeof(DirEntry);
            
            for (int j = 0; j < max_entries; j++) {
                if (entries[j].inode != 0 && strcmp(entries[j].name, name) == 0) {
                    entries[j].inode = 0;
                    entries[j].name[0] = '\0';
                    inode->modify_time = time(NULL);
                    return 0;
                }
            }
            
            block = fs->data_blocks[block].next;
        }
    }
    
    return -1;
}

/* 在目录中查找条目 */
int dir_find_entry(FileSystem *fs, int dir_inode, const char *name) {
    Inode *inode = inode_get(fs, dir_inode);
    if (!inode || inode->type != FILE_TYPE_DIR) {
        return -1;
    }
    
    for (int i = 0; i < DIRECT_BLOCKS && inode->direct[i] != BLOCK_EOF; i++) {
        int block = inode->direct[i];
        
        while (block != BLOCK_EOF && block < TOTAL_BLOCKS) {
            DirEntry *entries = (DirEntry*)fs->data_blocks[block].data;
            int max_entries = (BLOCK_SIZE - 2) / sizeof(DirEntry);
            
            for (int j = 0; j < max_entries; j++) {
                if (entries[j].inode != 0 && strcmp(entries[j].name, name) == 0) {
                    return entries[j].inode;
                }
            }
            
            block = fs->data_blocks[block].next;
        }
    }
    
    return -1;
}

/* 检查目录是否为空（只有.和..） */
int dir_is_empty(FileSystem *fs, int dir_inode) {
    Inode *inode = inode_get(fs, dir_inode);
    if (!inode || inode->type != FILE_TYPE_DIR) {
        return 0;
    }
    
    int count = 0;
    
    for (int i = 0; i < DIRECT_BLOCKS && inode->direct[i] != BLOCK_EOF; i++) {
        int block = inode->direct[i];
        
        while (block != BLOCK_EOF && block < TOTAL_BLOCKS) {
            DirEntry *entries = (DirEntry*)fs->data_blocks[block].data;
            int max_entries = (BLOCK_SIZE - 2) / sizeof(DirEntry);
            
            for (int j = 0; j < max_entries; j++) {
                if (entries[j].inode != 0 && entries[j].name[0] != '\0') {
                    if (strcmp(entries[j].name, ".") != 0 && 
                        strcmp(entries[j].name, "..") != 0) {
                        count++;
                    }
                }
            }
            
            block = fs->data_blocks[block].next;
        }
    }
    
    return count == 0;
}

/* 列出目录内容 */
void dir_list(FileSystem *fs, int dir_inode) {
    Inode *inode = inode_get(fs, dir_inode);
    if (!inode || inode->type != FILE_TYPE_DIR) {
        print_error("不是有效的目录");
        return;
    }
    
    printf("\n%-4s %-6s %-5s %10s  %-20s %s\n", 
           "类型", "Inode", "权限", "大小", "修改时间", "名称");
    printf("--------------------------------------------------------------------------------\n");
    
    int file_count = 0, dir_count = 0;
    unsigned int total_size = 0;
    
    for (int i = 0; i < DIRECT_BLOCKS && inode->direct[i] != BLOCK_EOF; i++) {
        int block = inode->direct[i];
        
        while (block != BLOCK_EOF && block < TOTAL_BLOCKS) {
            DirEntry *entries = (DirEntry*)fs->data_blocks[block].data;
            int max_entries = (BLOCK_SIZE - 2) / sizeof(DirEntry);
            
            for (int j = 0; j < max_entries; j++) {
                if (entries[j].inode != 0 && entries[j].name[0] != '\0') {
                    Inode *entry_inode = inode_get(fs, entries[j].inode);
                    if (entry_inode) {
                        char perm_buf[4], size_buf[16], time_buf[32];
                        const char *type_char;
                        
                        if (entry_inode->type == FILE_TYPE_DIR) {
                            type_char = "d";
                            dir_count++;
                        } else {
                            type_char = "-";
                            file_count++;
                            total_size += entry_inode->size;
                        }
                        
                        get_perm_string(entry_inode->permission, perm_buf);
                        format_size(entry_inode->size, size_buf);
                        format_time(entry_inode->modify_time, time_buf);
                        
                        printf("%-4s %-6d %-5s %10s  %-20s %s%s\n",
                               type_char,
                               entries[j].inode,
                               perm_buf,
                               size_buf,
                               time_buf,
                               entries[j].name,
                               entry_inode->type == FILE_TYPE_DIR ? "/" : "");
                    }
                }
            }
            
            block = fs->data_blocks[block].next;
        }
    }
    
    printf("--------------------------------------------------------------------------------\n");
    char total_buf[16];
    format_size(total_size, total_buf);
    printf("共 %d 个文件, %d 个目录, 文件总大小: %s\n", file_count, dir_count, total_buf);
}

/* ==================== 路径解析实现 ==================== */

/* 解析路径，返回最终的inode号 */
int path_resolve(FileSystem *fs, const char *path) {
    if (!path || path[0] == '\0') {
        return fs->current_dir_inode;
    }
    
    int current_inode;
    
    /* 绝对路径从根目录开始 */
    if (path[0] == '/') {
        current_inode = ROOT_INODE;
        path++;
    } else {
        current_inode = fs->current_dir_inode;
    }
    
    if (path[0] == '\0') {
        return current_inode;
    }
    
    char path_copy[MAX_PATH];
    strncpy(path_copy, path, MAX_PATH - 1);
    path_copy[MAX_PATH - 1] = '\0';
    
    char *token = strtok(path_copy, "/");
    
    while (token != NULL) {
        if (strlen(token) == 0) {
            token = strtok(NULL, "/");
            continue;
        }
        
        int next_inode = dir_find_entry(fs, current_inode, token);
        if (next_inode < 0) {
            return -1;
        }
        
        Inode *inode = inode_get(fs, next_inode);
        if (!inode) {
            return -1;
        }
        
        /* 如果还有后续路径，必须是目录 */
        char *next_token = strtok(NULL, "/");
        if (next_token != NULL && inode->type != FILE_TYPE_DIR) {
            return -1;
        }
        
        current_inode = next_inode;
        token = next_token;
    }
    
    return current_inode;
}

/* 更新当前路径字符串 */
void path_update_current(FileSystem *fs) {
    if (fs->current_dir_inode == ROOT_INODE) {
        strcpy(fs->current_path, "/");
        return;
    }
    
    /* 通过向上遍历构建路径 */
    char path_parts[32][MAX_FILENAME];
    int depth = 0;
    int current = fs->current_dir_inode;
    
    while (current != ROOT_INODE && depth < 32) {
        /* 找到当前目录在父目录中的名称 */
        int parent = dir_find_entry(fs, current, "..");
        if (parent < 0) break;
        
        Inode *parent_inode = inode_get(fs, parent);
        if (!parent_inode || parent_inode->type != FILE_TYPE_DIR) break;
        
        /* 在父目录中查找当前目录的名称 */
        int found = 0;
        for (int i = 0; i < DIRECT_BLOCKS && parent_inode->direct[i] != BLOCK_EOF; i++) {
            int block = parent_inode->direct[i];
            
            while (block != BLOCK_EOF && block < TOTAL_BLOCKS && !found) {
                DirEntry *entries = (DirEntry*)fs->data_blocks[block].data;
                int max_entries = (BLOCK_SIZE - 2) / sizeof(DirEntry);
                
                for (int j = 0; j < max_entries; j++) {
                    if (entries[j].inode == current && 
                        strcmp(entries[j].name, ".") != 0 &&
                        strcmp(entries[j].name, "..") != 0) {
                        strcpy(path_parts[depth], entries[j].name);
                        found = 1;
                        break;
                    }
                }
                
                block = fs->data_blocks[block].next;
            }
            if (found) break;
        }
        
        if (!found) break;
        
        depth++;
        current = parent;
    }
    
    /* 构建路径字符串 */
    fs->current_path[0] = '\0';
    for (int i = depth - 1; i >= 0; i--) {
        strcat(fs->current_path, "/");
        strcat(fs->current_path, path_parts[i]);
    }
    
    if (fs->current_path[0] == '\0') {
        strcpy(fs->current_path, "/");
    }
}

/* ==================== 文件系统初始化实现 ==================== */

/* 格式化文件系统 */
void fs_format(FileSystem *fs) {
    memset(fs, 0, sizeof(FileSystem));
    
    /* 初始化超级块 */
    fs->super_block.magic_number = 0xEF53;  /* Ext2魔数 */
    fs->super_block.total_blocks = TOTAL_BLOCKS;
    fs->super_block.total_inodes = TOTAL_INODES;
    fs->super_block.free_blocks = TOTAL_BLOCKS;
    fs->super_block.free_inodes = TOTAL_INODES;
    fs->super_block.block_size = BLOCK_SIZE;
    fs->super_block.first_data_block = 0;
    fs->super_block.mount_time = time(NULL);
    fs->super_block.write_time = time(NULL);
    fs->super_block.state = 0;
    
    /* 初始化组描述符 */
    fs->group_desc.block_bitmap = 0;
    fs->group_desc.inode_bitmap = 0;
    fs->group_desc.inode_table = 0;
    fs->group_desc.free_blocks_count = TOTAL_BLOCKS;
    fs->group_desc.free_inodes_count = TOTAL_INODES;
    fs->group_desc.used_dirs_count = 0;
    
    /* 初始化所有数据块的next指针 */
    for (int i = 0; i < TOTAL_BLOCKS; i++) {
        fs->data_blocks[i].next = BLOCK_EOF;
    }
    
    /* 创建根目录 */
    int root_inode = inode_create(fs, FILE_TYPE_DIR, DEFAULT_DIR_PERM);
    if (root_inode != ROOT_INODE) {
        print_error("创建根目录失败");
        return;
    }
    
    /* 为根目录分配一个数据块 */
    int root_block = block_alloc_for_file(fs, ROOT_INODE);
    if (root_block < 0) {
        print_error("分配根目录数据块失败");
        return;
    }
    
    /* 初始化根目录的 . 和 .. 条目 */
    DirEntry *root_entries = (DirEntry*)fs->data_blocks[root_block].data;
    root_entries[0].inode = ROOT_INODE;
    strcpy(root_entries[0].name, ".");
    root_entries[1].inode = ROOT_INODE;
    strcpy(root_entries[1].name, "..");
    
    fs->inode_table[ROOT_INODE].size = BLOCK_SIZE;
    
    /* 设置当前目录为根目录 */
    fs->current_dir_inode = ROOT_INODE;
    strcpy(fs->current_path, "/");
    
    print_success("文件系统格式化完成");
    printf("  总块数: %d, 总Inode数: %d, 块大小: %d 字节\n",
           TOTAL_BLOCKS, TOTAL_INODES, BLOCK_SIZE);
}

/* 初始化文件系统 */
void fs_init(FileSystem *fs) {
    fs_format(fs);
}

/* 保存文件系统到文件 */
int fs_save(FileSystem *fs, const char *filename) {
    FILE *fp = fopen(filename, "wb");
    if (!fp) {
        print_error("无法创建保存文件");
        return -1;
    }
    
    fs->super_block.write_time = time(NULL);
    fs->super_block.state = 0;  /* clean */
    
    size_t written = fwrite(fs, sizeof(FileSystem), 1, fp);
    fclose(fp);
    
    if (written != 1) {
        print_error("保存文件系统失败");
        return -1;
    }
    
    print_success("文件系统状态已保存");
    return 0;
}

/* 从文件加载文件系统 */
int fs_load(FileSystem *fs, const char *filename) {
    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        print_info("未找到保存的文件系统，将创建新的文件系统");
        fs_format(fs);
        return 0;
    }
    
    size_t read_size = fread(fs, sizeof(FileSystem), 1, fp);
    fclose(fp);
    
    if (read_size != 1) {
        print_error("读取文件系统失败，将创建新的文件系统");
        fs_format(fs);
        return 0;
    }
    
    /* 验证魔数 */
    if (fs->super_block.magic_number != 0xEF53) {
        print_error("文件系统格式错误，将创建新的文件系统");
        fs_format(fs);
        return 0;
    }
    
    fs->super_block.mount_time = time(NULL);
    fs->super_block.state = 1;  /* dirty */
    
    print_success("文件系统状态已恢复");
    printf("  上次保存时间: ");
    char time_buf[32];
    format_time(fs->super_block.write_time, time_buf);
    printf("%s\n", time_buf);
    printf("  当前目录: %s\n", fs->current_path);
    
    return 0;
}
