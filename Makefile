# 文件系统模拟器 Makefile
# 操作系统实验 - 实验十二

CC = gcc
CFLAGS = -Wall -Wextra -g -std=c99
TARGET = filesystem
SRCS = main.c fs_core.c fs_commands.c
OBJS = $(SRCS:.c=.o)

# 默认目标
all: $(TARGET)

# 链接
$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^
	@echo ""
	@echo "编译完成！运行 ./$(TARGET) 启动程序"
	@echo ""

# 编译
%.o: %.c fs.h
	$(CC) $(CFLAGS) -c $< -o $@

# 清理
clean:
	rm -f $(OBJS) $(TARGET) filesystem.dat
	@echo "清理完成"

# 清理并重新编译
rebuild: clean all

# 运行
run: $(TARGET)
	./$(TARGET)

# 帮助
help:
	@echo "可用目标:"
	@echo "  all     - 编译程序 (默认)"
	@echo "  clean   - 清理编译文件和保存的文件系统数据"
	@echo "  rebuild - 清理并重新编译"
	@echo "  run     - 编译并运行程序"
	@echo "  help    - 显示此帮助信息"

.PHONY: all clean rebuild run help
