#include "include.h"

char* IP = "172.40.1.52";
char name[30] = { 0 };
int size = 3;
int clientfds[10] = { 0 };
time_t now_time;

USER clients[10] = { 0 };

/**
 * @brief 对read函数再次封装，必定读取指定字节的数据
 *
 * @param confd 连接套接字描述符
 * @param buf 保存读取到的数据
 * @param len 指定读取多少字节的数据
 * @return int
 *      1、成功返回实际读取到的字节数
 *          a. 读取到了len个字节的数据
 *          b. 无法读取到len个字节的数据，对方已经断开连接，则返回实际读取到的字节数
 *      2、读取失败，返回-1
 */
int readn(int confd, char* buf, int len)
{
    int readed_bytes = 0; // 实际读取到的字节数
    int ret = -1;

    while (1)
    {
        // 读取指定长度的数据
        ret = read(confd, buf + readed_bytes, len - readed_bytes);

        // 读错了
        if (ret == -1)
            return -1;

        // 连接已经断开
        if (ret == 0)
            return readed_bytes;

        // 记录成功读取到的字节数
        readed_bytes += ret;

        // 已经读取到了指定的字节的数据
        if (readed_bytes == len)
            return readed_bytes;
    }
}

/**
 * 将日志信息写入文件
 * @param message 要记录的消息
 */
void write_log(const char* message)
{
    FILE* log_file = fopen("../data/active.log", "a");
    if (log_file == NULL)
    {
        // 如果目录不存在，创建目录
        system("mkdir -p ../data");
        log_file = fopen("../data/active.log", "a");
        if (log_file == NULL)
        {
            perror("无法创建日志文件");
            exit(1);
        }
    }

    // 获取当前时间
    time(&now_time);
    // char* time_str = ctime(&now_time);
    // time_str[strlen(time_str) - 1] = '\0'; // 去掉换行符

    struct tm* tm_info = localtime(&now_time);
    char time_str[20] = { 0 };
    //time_str[strlen(time_str) - 1] = '\0'; // 去掉换行符
    strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", tm_info);

    // 写入时间戳和消息
    /* 如果消息已经包含时间戳，则不再添加 */
    if (strncmp(message, "[", 1) != 0)
    {
        fprintf(log_file, "[%s] %s\n", time_str, message);
    }
    else
    {
        fprintf(log_file, "%s\n", message);
    }
    fclose(log_file);
}

//发送群聊(广播)信息
void send_message(char* send_buf, char* temp_buf, int len, int type)
{
    snprintf(send_buf, 1024, "%04d%04d%s", len, type, temp_buf);
    for (int i = 0; i < size; i++)
    {
        if (clients[i].user_fd != 0)
        {
            printf("转发给 %s(%d)的消息: %s\n", clients[i].user_name, clients[i].user_fd, temp_buf);
            write(clients[i].user_fd, send_buf, len + 8);
        }
    }
}

//发送私聊消息
void send_private_message(char* send_buf, char* temp_buf, int len, const char* username)
{
    int target_fd = -1;
    // 查找目标用户
    for (int i = 0; i < size; i++)
    {
        if (clients[i].user_fd != 0 && strcmp(clients[i].user_name, username) == 0)
        {
            target_fd = clients[i].user_fd;
            break;
        }
    }

    if (target_fd != -1)
    {
        // 发送私聊消息给目标用户 - 使用PRIV_MSG类型确保客户端正确处理
        snprintf(send_buf, 1024, "%04d%04d%s", len, PRIV_MSG, temp_buf);
        write(target_fd, send_buf, len + 8);
        // printf("私聊消息已发送给 %s(fd:%d): %s\n", username, target_fd, temp_buf);
    }
    else
    {
        printf("用户 %s 不存在或已离线\n", username);
    }
}

//清理客户端结构体信息
void clear_clientfd(int confd)
{
    for (int i = 0; i < size; i++)
    {
        if (confd == clients[i].user_fd)
        {
            printf("用户 %s 断开连接\n",
                strlen(clients[i].user_name) > 0 ? clients[i].user_name : "未知用户");
            memset(&clients[i], 0, sizeof(USER));
            close(confd);
            break;
        }
    }
}