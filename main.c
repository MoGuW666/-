/*
 * 文件系统模拟器 - 主程序
 * 
 * 实验十二：文件系统模拟
 * 
 * 功能说明：
 *   在内存中模拟Ext2文件系统的运行
 *   支持基本的文件和目录操作命令
 * 
 * 状态机：
 *   状态0: 初始化
 *   状态1: 等待 enter/quit 命令
 *   状态2: 文件系统操作模式
 *   状态3: 程序结束
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "fs.h"

#define MAX_CMD_LENGTH 256

/* 程序状态定义 */
typedef enum {
    STATE_INIT = 0,
    STATE_WAIT_ENTER = 1,
    STATE_WORKING = 2,
    STATE_EXIT = 3
} ProgramState;

/* 全局文件系统实例 */
static FileSystem g_fs;

/* 去除字符串首尾空白 */
static char* trim(char *str) {
    char *end;
    
    /* 去除首部空白 */
    while (isspace((unsigned char)*str)) str++;
    
    if (*str == 0) return str;
    
    /* 去除尾部空白 */
    end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;
    
    *(end + 1) = '\0';
    
    return str;
}

/* 打印欢迎信息 */
static void print_welcome(void) {
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════════╗\n");
    printf("║           文件系统模拟器 (Ext2 File System Simulator)        ║\n");
    printf("║                     操作系统实验 - 实验十二                  ║\n");
    printf("╠══════════════════════════════════════════════════════════════╣\n");
    printf("║  本程序在内存中模拟Ext2文件系统的基本结构和操作              ║\n");
    printf("║  支持文件和目录的创建、删除、浏览等基本功能                  ║\n");
    printf("╚══════════════════════════════════════════════════════════════╝\n");
    printf("\n");
}

/* 打印状态1的帮助信息 */
static void print_help_state1(void) {
    printf("\n可用命令:\n");
    printf("  enter  - 进入文件系统 (加载上次保存的状态或创建新系统)\n");
    printf("  quit   - 退出程序\n");
    printf("\n");
}

/* 打印状态2的帮助信息 */
static void print_help_state2(void) {
    printf("\n可用命令:\n");
    printf("  touch <文件名>           - 创建空文件或更新文件时间\n");
    printf("  touch <大小> <文件名>    - 创建指定大小的文件\n");
    printf("  rm <文件名>              - 删除文件\n");
    printf("  mkdir <目录名>           - 创建目录\n");
    printf("  rmdir <目录名>           - 删除空目录\n");
    printf("  cd <路径>                - 切换当前目录 (cd .. 返回上级)\n");
    printf("  ls [路径]                - 列出目录内容\n");
    printf("  pwd                      - 显示当前路径\n");
    printf("  stat                     - 显示文件系统状态\n");
    printf("  help                     - 显示帮助信息\n");
    printf("  exit                     - 保存状态并退出文件系统\n");
    printf("\n");
}

/* 显示文件系统状态 */
static void show_fs_status(FileSystem *fs) {
    printf("\n========== 文件系统状态 ==========\n");
    printf("魔数: 0x%X (Ext2)\n", fs->super_block.magic_number);
    printf("块大小: %u 字节\n", fs->super_block.block_size);
    printf("总块数: %u\n", fs->super_block.total_blocks);
    printf("空闲块: %u (%.1f%%)\n", 
           fs->super_block.free_blocks,
           100.0 * fs->super_block.free_blocks / fs->super_block.total_blocks);
    printf("总Inode数: %u\n", fs->super_block.total_inodes);
    printf("空闲Inode: %u (%.1f%%)\n", 
           fs->super_block.free_inodes,
           100.0 * fs->super_block.free_inodes / fs->super_block.total_inodes);
    printf("目录数: %u\n", fs->group_desc.used_dirs_count);
    
    char time_buf[32];
    format_time(fs->super_block.mount_time, time_buf);
    printf("挂载时间: %s\n", time_buf);
    format_time(fs->super_block.write_time, time_buf);
    printf("上次写入: %s\n", time_buf);
    
    printf("当前目录: %s\n", fs->current_path);
    printf("==================================\n\n");
}

/* 处理状态1的命令 */
static ProgramState handle_state1(const char *cmd) {
    if (strcmp(cmd, "enter") == 0) {
        printf("\n正在加载文件系统...\n");
        fs_load(&g_fs, SAVE_FILENAME);
        print_help_state2();
        return STATE_WORKING;
    }
    else if (strcmp(cmd, "quit") == 0 || strcmp(cmd, "q") == 0) {
        printf("\n感谢使用，再见！\n\n");
        return STATE_EXIT;
    }
    else if (strcmp(cmd, "help") == 0) {
        print_help_state1();
        return STATE_WAIT_ENTER;
    }
    else if (cmd[0] != '\0') {
        printf("未知命令: %s\n", cmd);
        print_help_state1();
        return STATE_WAIT_ENTER;
    }
    
    return STATE_WAIT_ENTER;
}

/* 处理状态2的命令 */
static ProgramState handle_state2(const char *cmd) {
    char cmd_copy[MAX_CMD_LENGTH];
    strncpy(cmd_copy, cmd, MAX_CMD_LENGTH - 1);
    cmd_copy[MAX_CMD_LENGTH - 1] = '\0';
    
    /* 分离命令和参数 */
    char *command = strtok(cmd_copy, " ");
    if (!command) return STATE_WORKING;
    
    char *args = strtok(NULL, "");
    if (args) args = trim(args);
    
    /* 命令处理 */
    if (strcmp(command, "exit") == 0) {
        printf("\n正在保存文件系统状态...\n");
        fs_save(&g_fs, SAVE_FILENAME);
        printf("已退出文件系统，输入 'enter' 重新进入或 'quit' 退出程序\n\n");
        return STATE_WAIT_ENTER;
    }
    else if (strcmp(command, "touch") == 0) {
        cmd_touch(&g_fs, args);
    }
    else if (strcmp(command, "rm") == 0) {
        cmd_rm(&g_fs, args);
    }
    else if (strcmp(command, "mkdir") == 0) {
        cmd_mkdir(&g_fs, args);
    }
    else if (strcmp(command, "rmdir") == 0) {
        cmd_rmdir(&g_fs, args);
    }
    else if (strcmp(command, "cd") == 0) {
        cmd_cd(&g_fs, args);
    }
    else if (strcmp(command, "ls") == 0) {
        cmd_ls(&g_fs, args);
    }
    else if (strcmp(command, "pwd") == 0) {
        printf("当前目录: %s\n", g_fs.current_path);
    }
    else if (strcmp(command, "stat") == 0) {
        show_fs_status(&g_fs);
    }
    else if (strcmp(command, "help") == 0) {
        print_help_state2();
    }
    else if (strcmp(command, "clear") == 0) {
        system("clear");
    }
    else if (command[0] != '\0') {
        printf("未知命令: %s (输入 'help' 查看可用命令)\n", command);
    }
    
    return STATE_WORKING;
}

/* 获取命令提示符 */
static void get_prompt(ProgramState state, char *prompt) {
    switch (state) {
        case STATE_WAIT_ENTER:
            sprintf(prompt, "filesystem> ");
            break;
        case STATE_WORKING:
            sprintf(prompt, "[%s]$ ", g_fs.current_path);
            break;
        default:
            sprintf(prompt, "> ");
            break;
    }
}

/* 主函数 */
int main(void) {
    ProgramState state = STATE_INIT;
    char input[MAX_CMD_LENGTH];
    char prompt[MAX_PATH + 16];
    
    /* 状态0: 初始化 */
    print_welcome();
    
    /* 转到状态1 */
    state = STATE_WAIT_ENTER;
    print_help_state1();
    
    /* 主循环 */
    while (state != STATE_EXIT) {
        get_prompt(state, prompt);
        printf("%s", prompt);
        fflush(stdout);
        
        if (fgets(input, sizeof(input), stdin) == NULL) {
            printf("\n");
            break;
        }
        
        /* 去除换行符和空白 */
        char *cmd = trim(input);
        
        /* 根据当前状态处理命令 */
        switch (state) {
            case STATE_WAIT_ENTER:
                state = handle_state1(cmd);
                break;
            case STATE_WORKING:
                state = handle_state2(cmd);
                break;
            default:
                break;
        }
    }
    
    return 0;
}
