/*
 * 文件系统模拟器 - 命令实现
 */

#include "fs.h"

/* ==================== touch命令实现 ==================== */

int cmd_touch(FileSystem *fs, const char *args) {
    if (!args || args[0] == '\0') {
        print_error("用法: touch <文件名> 或 touch <大小> <文件名>");
        return -1;
    }
    
    char args_copy[MAX_PATH];
    strncpy(args_copy, args, MAX_PATH - 1);
    args_copy[MAX_PATH - 1] = '\0';
    
    /* 解析参数 */
    char *first_arg = strtok(args_copy, " ");
    char *second_arg = strtok(NULL, " ");
    
    unsigned int size = 0;
    const char *filename;
    
    if (second_arg != NULL) {
        /* touch <size> <filename> */
        size = atoi(first_arg);
        filename = second_arg;
    } else {
        /* touch <filename> */
        filename = first_arg;
    }
    
    /* 检查文件名 */
    if (strlen(filename) >= MAX_FILENAME) {
        print_error("文件名过长");
        return -1;
    }
    
    if (strchr(filename, '/') != NULL) {
        print_error("文件名不能包含'/'");
        return -1;
    }
    
    /* 检查文件是否已存在 */
    int existing_inode = dir_find_entry(fs, fs->current_dir_inode, filename);
    
    if (existing_inode >= 0) {
        /* 文件已存在，更新时间和大小 */
        Inode *inode = inode_get(fs, existing_inode);
        if (!inode) {
            print_error("获取文件信息失败");
            return -1;
        }
        
        if (inode->type == FILE_TYPE_DIR) {
            print_error("不能对目录使用touch");
            return -1;
        }
        
        inode->modify_time = time(NULL);
        inode->access_time = time(NULL);
        
        if (second_arg != NULL) {
            /* 需要调整文件大小 */
            if (size > inode->size) {
                /* 增大文件 */
                unsigned int blocks_needed = (size + BLOCK_SIZE - 3) / (BLOCK_SIZE - 2);
                while (inode->blocks_count < blocks_needed) {
                    if (block_alloc_for_file(fs, existing_inode) < 0) {
                        print_error("磁盘空间不足");
                        return -1;
                    }
                }
            }
            inode->size = size;
            printf("文件 '%s' 大小已修改为 %u 字节\n", filename, size);
        } else {
            printf("文件 '%s' 时间已更新\n", filename);
        }
        
        return 0;
    }
    
    /* 创建新文件 */
    int new_inode = inode_create(fs, FILE_TYPE_FILE, DEFAULT_FILE_PERM);
    if (new_inode < 0) {
        print_error("inode不足，无法创建文件");
        return -1;
    }
    
    /* 添加到当前目录 */
    if (dir_add_entry(fs, fs->current_dir_inode, filename, new_inode) < 0) {
        inode_free(fs, new_inode);
        print_error("无法添加目录项");
        return -1;
    }
    
    Inode *inode = inode_get(fs, new_inode);
    
    /* 如果指定了大小，分配数据块 */
    if (size > 0) {
        unsigned int blocks_needed = (size + BLOCK_SIZE - 3) / (BLOCK_SIZE - 2);
        for (unsigned int i = 0; i < blocks_needed; i++) {
            if (block_alloc_for_file(fs, new_inode) < 0) {
                print_error("磁盘空间不足");
                /* 不回滚，文件已创建但可能不完整 */
                break;
            }
        }
        inode->size = size;
    }
    
    char size_buf[16];
    format_size(inode->size, size_buf);
    printf("创建文件 '%s' (inode=%d, 大小=%s, 块数=%d)\n", 
           filename, new_inode, size_buf, inode->blocks_count);
    
    return 0;
}

/* ==================== rm命令实现 ==================== */

int cmd_rm(FileSystem *fs, const char *filename) {
    if (!filename || filename[0] == '\0') {
        print_error("用法: rm <文件名>");
        return -1;
    }
    
    /* 查找文件 */
    int target_inode = dir_find_entry(fs, fs->current_dir_inode, filename);
    if (target_inode < 0) {
        print_error("文件不存在");
        return -1;
    }
    
    Inode *inode = inode_get(fs, target_inode);
    if (!inode) {
        print_error("获取文件信息失败");
        return -1;
    }
    
    /* 不能删除目录 */
    if (inode->type == FILE_TYPE_DIR) {
        print_error("不能用rm删除目录，请使用rmdir");
        return -1;
    }
    
    /* 从目录中删除条目 */
    if (dir_remove_entry(fs, fs->current_dir_inode, filename) < 0) {
        print_error("删除目录项失败");
        return -1;
    }
    
    /* 减少链接计数 */
    inode->links_count--;
    
    /* 如果链接计数为0，释放inode和数据块 */
    if (inode->links_count == 0) {
        unsigned int freed_blocks = inode->blocks_count;
        inode_free(fs, target_inode);
        printf("删除文件 '%s' (释放了 %u 个数据块)\n", filename, freed_blocks);
    } else {
        printf("删除文件 '%s' (链接计数: %d)\n", filename, inode->links_count);
    }
    
    return 0;
}

/* ==================== mkdir命令实现 ==================== */

int cmd_mkdir(FileSystem *fs, const char *dirname) {
    if (!dirname || dirname[0] == '\0') {
        print_error("用法: mkdir <目录名>");
        return -1;
    }
    
    /* 检查目录名 */
    if (strlen(dirname) >= MAX_FILENAME) {
        print_error("目录名过长");
        return -1;
    }
    
    if (strchr(dirname, '/') != NULL) {
        print_error("目录名不能包含'/'");
        return -1;
    }
    
    if (strcmp(dirname, ".") == 0 || strcmp(dirname, "..") == 0) {
        print_error("不能使用'.'或'..'作为目录名");
        return -1;
    }
    
    /* 检查是否已存在 */
    if (dir_find_entry(fs, fs->current_dir_inode, dirname) >= 0) {
        print_error("同名文件或目录已存在");
        return -1;
    }
    
    /* 创建新目录的inode */
    int new_inode = inode_create(fs, FILE_TYPE_DIR, DEFAULT_DIR_PERM);
    if (new_inode < 0) {
        print_error("inode不足，无法创建目录");
        return -1;
    }
    
    /* 为新目录分配数据块 */
    int new_block = block_alloc_for_file(fs, new_inode);
    if (new_block < 0) {
        inode_free(fs, new_inode);
        print_error("磁盘空间不足");
        return -1;
    }
    
    /* 初始化目录的 . 和 .. */
    DirEntry *entries = (DirEntry*)fs->data_blocks[new_block].data;
    entries[0].inode = new_inode;
    strcpy(entries[0].name, ".");
    entries[1].inode = fs->current_dir_inode;
    strcpy(entries[1].name, "..");
    
    fs->inode_table[new_inode].size = BLOCK_SIZE;
    
    /* 添加到当前目录 */
    if (dir_add_entry(fs, fs->current_dir_inode, dirname, new_inode) < 0) {
        inode_free(fs, new_inode);
        print_error("无法添加目录项");
        return -1;
    }
    
    printf("创建目录 '%s' (inode=%d)\n", dirname, new_inode);
    
    return 0;
}

/* ==================== rmdir命令实现 ==================== */

int cmd_rmdir(FileSystem *fs, const char *dirname) {
    if (!dirname || dirname[0] == '\0') {
        print_error("用法: rmdir <目录名>");
        return -1;
    }
    
    if (strcmp(dirname, ".") == 0 || strcmp(dirname, "..") == 0) {
        print_error("不能删除'.'或'..'");
        return -1;
    }
    
    /* 查找目录 */
    int target_inode = dir_find_entry(fs, fs->current_dir_inode, dirname);
    if (target_inode < 0) {
        print_error("目录不存在");
        return -1;
    }
    
    /* 不能删除根目录 */
    if (target_inode == ROOT_INODE) {
        print_error("不能删除根目录");
        return -1;
    }
    
    Inode *inode = inode_get(fs, target_inode);
    if (!inode) {
        print_error("获取目录信息失败");
        return -1;
    }
    
    /* 必须是目录 */
    if (inode->type != FILE_TYPE_DIR) {
        print_error("不是目录");
        return -1;
    }
    
    /* 不能删除当前目录 */
    if (target_inode == fs->current_dir_inode) {
        print_error("不能删除当前工作目录");
        return -1;
    }
    
    /* 检查目录是否为空 */
    if (!dir_is_empty(fs, target_inode)) {
        print_error("目录不为空");
        return -1;
    }
    
    /* 从父目录中删除条目 */
    if (dir_remove_entry(fs, fs->current_dir_inode, dirname) < 0) {
        print_error("删除目录项失败");
        return -1;
    }
    
    /* 释放目录的inode和数据块 */
    inode_free(fs, target_inode);
    
    printf("删除目录 '%s'\n", dirname);
    
    return 0;
}

/* ==================== cd命令实现 ==================== */

int cmd_cd(FileSystem *fs, const char *path) {
    if (!path || path[0] == '\0' || strcmp(path, "~") == 0) {
        /* 切换到根目录 */
        fs->current_dir_inode = ROOT_INODE;
        strcpy(fs->current_path, "/");
        printf("切换到根目录 /\n");
        return 0;
    }
    
    int target_inode;
    
    /* 处理特殊路径 */
    if (strcmp(path, "..") == 0) {
        target_inode = dir_find_entry(fs, fs->current_dir_inode, "..");
    } else if (strcmp(path, ".") == 0) {
        target_inode = fs->current_dir_inode;
    } else {
        target_inode = path_resolve(fs, path);
    }
    
    if (target_inode < 0) {
        print_error("目录不存在");
        return -1;
    }
    
    Inode *inode = inode_get(fs, target_inode);
    if (!inode) {
        print_error("获取目录信息失败");
        return -1;
    }
    
    if (inode->type != FILE_TYPE_DIR) {
        print_error("不是目录");
        return -1;
    }
    
    /* 更新访问时间 */
    inode->access_time = time(NULL);
    
    fs->current_dir_inode = target_inode;
    path_update_current(fs);
    
    printf("切换到目录: %s\n", fs->current_path);
    
    return 0;
}

/* ==================== ls命令实现 ==================== */

int cmd_ls(FileSystem *fs, const char *args) {
    int target_inode;
    
    if (!args || args[0] == '\0') {
        target_inode = fs->current_dir_inode;
    } else {
        target_inode = path_resolve(fs, args);
        if (target_inode < 0) {
            print_error("目录不存在");
            return -1;
        }
    }
    
    Inode *inode = inode_get(fs, target_inode);
    if (!inode) {
        print_error("获取目录信息失败");
        return -1;
    }
    
    if (inode->type != FILE_TYPE_DIR) {
        /* 如果是文件，显示文件信息 */
        char perm_buf[4], size_buf[16], time_buf[32];
        get_perm_string(inode->permission, perm_buf);
        format_size(inode->size, size_buf);
        format_time(inode->modify_time, time_buf);
        
        printf("%-4s %-6d %-5s %10s  %-20s %s\n",
               "-", target_inode, perm_buf, size_buf, time_buf, args);
        return 0;
    }
    
    /* 更新访问时间 */
    inode->access_time = time(NULL);
    
    printf("目录: %s%s\n", 
           fs->current_path,
           (args && args[0] != '\0') ? args : "");
    
    dir_list(fs, target_inode);
    
    return 0;
}
