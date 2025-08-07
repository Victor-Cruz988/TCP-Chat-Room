# 编译器设置
CC = gcc
CFLAGS = -Wall -I../include
LDFLAGS = -lsqlite3 -lpthread

# 目录设置
SRCDIR = .
INCDIR = ../include
BINDIR = ../bin
OBJDIR = ../data/lib

# 源码文件
SERVER_SRCS = server.c public.c
CLIENT_SRCS = client.c public.c

# 目标文件路径替换：将每个.c替换成 ../data/lib/xxx.o
SERVER_OBJS = $(patsubst %.c,$(OBJDIR)/%.o,$(SERVER_SRCS))
CLIENT_OBJS = $(patsubst %.c,$(OBJDIR)/%.o,$(CLIENT_SRCS))

# 默认目标
all: $(BINDIR)/server $(BINDIR)/client

# 编译 server
$(BINDIR)/server: $(SERVER_OBJS)
	@mkdir -p $(BINDIR)
	$(CC) -o $@ $^ $(LDFLAGS)

# 编译 client
$(BINDIR)/client: $(CLIENT_OBJS)
	@mkdir -p $(BINDIR)
	$(CC) -o $@ $^ $(LDFLAGS)

# 编译规则：将 ../data/lib/xxx.o 依赖到当前目录下的 xxx.c
$(OBJDIR)/%.o: %.c
	@mkdir -p $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

# 清理目标
clean:
	rm -f $(OBJDIR)/*.o $(BINDIR)/server $(BINDIR)/client

# 声明伪目标
.PHONY: all clean