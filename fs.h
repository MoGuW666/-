#ifndef FS_H
#define FS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ==================== 文件系统常量定义 ==================== */

#define BLOCK_SIZE          512         // 每个数据块大小（字节）
#define TOTAL_BLOCKS        1024        // 总数据块数
#define TOTAL_INODES        128         // 总inode数
#define MAX_FILENAME        28          // 最大文件名长度
#define MAX_PATH            256         // 最大路径长度
#define DIRECT_BLOCKS       10          // 直接块指针数量
#define MAX_DIR_ENTRIES     ((BLOCK_SIZE - 2) / sizeof(DirEntry))  // 每个目录块最大条目数

#define ROOT_INODE          0           // 根目录inode号

/* 文件类型 */
#define FILE_TYPE_FREE      0           // 空闲
#define FILE_TYPE_FILE      1           // 普通文件
#define FILE_TYPE_DIR       2           // 目录

/* 文件权限 */
#define PERM_READ           0x04        // 读权限
#define PERM_WRITE          0x02        // 写权限
#define PERM_EXEC           0x01        // 执行权限
#define DEFAULT_FILE_PERM   (PERM_READ | PERM_WRITE)        // 默认文件权限 rw-
#define DEFAULT_DIR_PERM    (PERM_READ | PERM_WRITE | PERM_EXEC)  // 默认目录权限 rwx

/* 特殊标记 */
#define BLOCK_EOF           0xFFFF      // 数据块链表结束标记
#define BLOCK_FREE          0x0000      // 空闲块标记

/* 保存文件名 */
#define SAVE_FILENAME       "filesystem.dat"

/* ==================== 数据结构定义 ==================== */

/* 超级块 - 存储文件系统的全局信息 */
typedef struct {
    unsigned int    magic_number;       // 魔数，用于验证文件系统
    unsigned int    total_blocks;       // 总块数
    unsigned int    total_inodes;       // 总inode数
    unsigned int    free_blocks;        // 空闲块数
    unsigned int    free_inodes;        // 空闲inode数
    unsigned int    block_size;         // 块大小
    unsigned int    first_data_block;   // 第一个数据块位置
    time_t          mount_time;         // 挂载时间
    time_t          write_time;         // 最后写入时间
    unsigned int    state;              // 文件系统状态 (0=clean, 1=dirty)
} SuperBlock;

/* 组描述符 - 存储块组信息 */
typedef struct {
    unsigned int    block_bitmap;       // 块位图起始块号
    unsigned int    inode_bitmap;       // inode位图起始块号
    unsigned int    inode_table;        // inode表起始块号
    unsigned int    free_blocks_count;  // 空闲块数
    unsigned int    free_inodes_count;  // 空闲inode数
    unsigned int    used_dirs_count;    // 目录数
} GroupDesc;

/* Inode结构 - 存储文件/目录的元数据 */
typedef struct {
    unsigned char   type;               // 文件类型
    unsigned char   permission;         // 权限 (rwx)
    unsigned int    size;               // 文件大小（字节）
    time_t          create_time;        // 创建时间
    time_t          modify_time;        // 修改时间
    time_t          access_time;        // 访问时间
    unsigned short  blocks_count;       // 占用块数
    unsigned short  direct[DIRECT_BLOCKS];  // 直接块指针
    unsigned short  links_count;        // 硬链接计数
} Inode;

/* 目录项结构 */
typedef struct {
    unsigned short  inode;              // inode号
    char            name[MAX_FILENAME]; // 文件名
} DirEntry;

/* 数据块结构 - 前2字节为指向下一块的指针 */
typedef struct {
    unsigned short  next;               // 指向下一个数据块（链表）
    char            data[BLOCK_SIZE - 2];  // 实际数据
} DataBlock;

/* ==================== 文件系统整体结构 ==================== */

typedef struct {
    SuperBlock      super_block;                    // 超级块
    GroupDesc       group_desc;                     // 组描述符
    unsigned char   block_bitmap[TOTAL_BLOCKS / 8]; // 块位图
    unsigned char   inode_bitmap[TOTAL_INODES / 8]; // inode位图
    Inode           inode_table[TOTAL_INODES];      // inode表
    DataBlock       data_blocks[TOTAL_BLOCKS];      // 数据块
    
    /* 运行时状态 */
    unsigned short  current_dir_inode;              // 当前目录inode
    char            current_path[MAX_PATH];         // 当前路径字符串
} FileSystem;

/* ==================== 函数声明 ==================== */

/* 文件系统初始化与管理 */
void fs_init(FileSystem *fs);
int  fs_save(FileSystem *fs, const char *filename);
int  fs_load(FileSystem *fs, const char *filename);
void fs_format(FileSystem *fs);

/* 位图操作 */
int  bitmap_alloc_block(FileSystem *fs);
void bitmap_free_block(FileSystem *fs, int block_num);
int  bitmap_alloc_inode(FileSystem *fs);
void bitmap_free_inode(FileSystem *fs, int inode_num);
int  bitmap_test_block(FileSystem *fs, int block_num);
int  bitmap_test_inode(FileSystem *fs, int inode_num);

/* Inode操作 */
int  inode_create(FileSystem *fs, unsigned char type, unsigned char perm);
void inode_free(FileSystem *fs, int inode_num);
Inode* inode_get(FileSystem *fs, int inode_num);

/* 目录操作 */
int  dir_add_entry(FileSystem *fs, int dir_inode, const char *name, int entry_inode);
int  dir_remove_entry(FileSystem *fs, int dir_inode, const char *name);
int  dir_find_entry(FileSystem *fs, int dir_inode, const char *name);
int  dir_is_empty(FileSystem *fs, int dir_inode);
void dir_list(FileSystem *fs, int dir_inode);

/* 路径解析 */
int  path_resolve(FileSystem *fs, const char *path);
void path_update_current(FileSystem *fs);

/* 数据块操作 */
int  block_alloc_for_file(FileSystem *fs, int inode_num);
void block_free_chain(FileSystem *fs, int inode_num);

/* 用户命令实现 */
int  cmd_touch(FileSystem *fs, const char *args);
int  cmd_rm(FileSystem *fs, const char *filename);
int  cmd_mkdir(FileSystem *fs, const char *dirname);
int  cmd_rmdir(FileSystem *fs, const char *dirname);
int  cmd_cd(FileSystem *fs, const char *path);
int  cmd_ls(FileSystem *fs, const char *args);

/* 辅助函数 */
void print_error(const char *msg);
void print_success(const char *msg);
void print_info(const char *msg);
const char* get_type_string(unsigned char type);
const char* get_perm_string(unsigned char perm, char *buf);
void format_size(unsigned int size, char *buf);
void format_time(time_t t, char *buf);

#endif /* FS_H */
