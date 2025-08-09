#include "include.h"

int sockfd = -1;           // 服务端监听套接字

/**
 * 服务端初始化
 * @param port 监听端口
 */
void server_init(int port)
{
    // 1、创建通信节点(通信设备)
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd == -1)
    {
        perror("socket error");
        exit(1);
    }

    // 设置端口复用，避免"Address already in use"错误
    int opt = 1;
    setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // 2、绑定(准备通信地址)
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;                    // 协议族
    addr.sin_port = htons(port);                  // 端口号
    addr.sin_addr.s_addr = inet_addr("172.40.1.52"); // 本地的一个有效地址

    int ret = bind(sockfd, (struct sockaddr*)&addr, sizeof(addr));
    if (ret == -1)
    {
        perror("bind error");
        exit(1);
    }

    // 3、监听
    ret = listen(sockfd, 10);
    if (ret == -1)
    {
        perror("listen error");
        exit(1);
    }

    printf("服务器启动成功，监听端口: %d\n", port);
    write_log("聊天室服务器启动");
}

void* file_transfer_thread(void* arg)
{
    pthread_detach(pthread_self()); // 设置为分离线程

    // 解析传入的参数字符串：客户端fd:文件名:文件路径:文件大小
    char* param_str = (char*)arg;
    char* token;
    char* saveptr;

    // 解析客户端fd
    token = strtok_r(param_str, ":", &saveptr);
    int confd = atoi(token);

    // 解析文件名
    token = strtok_r(NULL, ":", &saveptr);
    char filename[256];
    strncpy(filename, token, sizeof(filename) - 1);
    filename[sizeof(filename) - 1] = '\0';

    // 解析文件路径
    token = strtok_r(NULL, ":", &saveptr);
    char filepath[512];
    strncpy(filepath, token, sizeof(filepath) - 1);
    filepath[sizeof(filepath) - 1] = '\0';

    // // 解析文件大小
    // token = strtok_r(NULL, ":", &saveptr);
    // long file_size = atol(token);

    int fd = open(filepath, O_RDONLY);
    if (fd == -1)
    {
        printf("文件读取失败: %s\n", filepath);
        free(param_str);
        pthread_exit(NULL);
    }

    char client_name[32] = "未知用户";
    for (int i = 0; i < size; i++)
    {
        if (clients[i].user_fd == confd && strlen(clients[i].user_name) > 0)
        {
            strncpy(client_name, clients[i].user_name, sizeof(client_name) - 1);
            client_name[sizeof(client_name) - 1] = '\0';
            break;
        }
    }


    char send_buf[1024] = { 0 };
    char read_buf[1016] = { 0 };
    int ret = -1;

    //先发送文件名
    int len = strlen(filename);
    int type = FILENAME;
    snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", len, type, filename);
    write(confd, send_buf, len + 8);

    printf("开始向用户 %s 发送文件 %s\n", client_name, filename);
    while (1)
    {
        memset(send_buf, 0, sizeof(send_buf));
        memset(read_buf, 0, sizeof(read_buf));

        ret = read(fd, read_buf, sizeof(read_buf));
        sprintf(send_buf, "%4d%4d", ret, FILEDATA);

        memcpy(send_buf + 8, read_buf, ret);
        write(confd, send_buf, ret + 8);

        if (ret == 0)
            break;
    }
    close(fd);

    memset(read_buf, 0, sizeof(read_buf));
    snprintf(read_buf, sizeof(read_buf), "文件 %s -> %s 传输完成", filename, client_name);
    printf("%s\n", read_buf);
    write_log(read_buf);

    free(param_str);
    pthread_exit(NULL);
}

/**
 * 处理客户端连接的线程函数
 * @param arg 客户端连接套接字描述符
 */
void* server_pthread(void* arg)
{
    pthread_detach(pthread_self()); // 设置线程为分离状态，结束时自动回收资源

    int confd = (long)arg;
    //接收客户端发送过来的消息
    //消息结构: 消息头 + 消息体
    //消息头: 消息体长度(4字节) + 消息类型(4字节)
    int len = -1, type = -1;
    char temp_buf[512] = { 0 }; //辅助缓冲区，调整大小匹配客户端
    char send_buf[1024] = { 0 }; //需要发送的数据对应的缓冲区
    int first_message = 1;

    int ret = -1;
    while (1)
    {
        memset(temp_buf, 0, sizeof(temp_buf));
        memset(send_buf, 0, sizeof(send_buf));
        len = -1, type = -1;

        // 读取消息头（8字节：4字节长度 + 4字节类型）
        ret = readn(confd, temp_buf, 8);
        if (ret <= 0)
        {
            //读取失败或者断开连接,把连接套接字描述符从数组中清除
            clear_clientfd(confd);
            pthread_exit(NULL);
        }

        // 解析消息头
        sscanf(temp_buf, "%4d%4d", &len, &type);

        //退出消息，则发送一条退出消息后退出聊天室
        if (type == QUIT_MSG)
        {
            memset(temp_buf, 0, sizeof(temp_buf)); //清空tempbuf
            // 客户端退出聊天室
            printf("客户端 (%d) 退出聊天室\n", confd);

            // 读取退出消息内容
            ret = readn(confd, temp_buf, len);
            if (ret <= 0) // 修复：添加错误检查
            {
                clear_clientfd(confd);
                pthread_exit(NULL);
            }

            //把需要退出群聊的客户端对应的连接套接字描述符从数组中清除
            clear_clientfd(confd);

            //转发退出信息
            len = strlen(temp_buf);
            send_message(send_buf, temp_buf, len, REG_MSG); // 修复：使用正确的type值

            // 记录退出日志，退出线程
            write_log(temp_buf);
            pthread_exit(NULL);
        }

        //如果消息是普通消息，则进行数据的转发
        else if (type == REG_MSG)
        {
            memset(temp_buf, 0, sizeof(temp_buf)); //清空tempbuf

            ret = readn(confd, temp_buf, len);
            if (ret <= 0)
            {
                //读取失败或者断开连接,把连接套接字描述符从数组中清除
                clear_clientfd(confd);
                pthread_exit(NULL);
            }

            // 检查是否是用户名注册消息（第一条消息）
            if (first_message && strncmp(temp_buf, "USER:", 5) == 0)
            {
                char* username = temp_buf + 5;
                // 直接设置用户名到对应的clients数组位置
                for (int i = 0; i < size; i++)
                {
                    if (clients[i].user_fd == confd)
                    {
                        strncpy(clients[i].user_name, username, sizeof(clients[i].user_name) - 1);
                        clients[i].user_name[sizeof(clients[i].user_name) - 1] = '\0';
                        
                        // 检查是否为管理员（用户名前5个字符为admin）
                        if (strncmp(username, "admin", 5) == 0)
                        {
                            clients[i].is_admin = 1;
                            printf("管理员 %s(fd:%d) 加入成功\n", username, confd);
                        }
                        else
                        {
                            clients[i].is_admin = 0;
                            printf("用户 %s(fd:%d) 加入成功\n", username, confd);
                        }
                        
                        clients[i].is_banned = 0; // 初始化为未被禁言
                        break;
                    }
                }
                first_message = 0; // 标记已处理第一条消息
                continue; // 不转发注册消息
            }

            first_message = 0; // 确保后续消息不再检查用户名

            // 检查发送者是否被禁言
            int is_sender_banned = 0;
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd == confd)
                {
                    is_sender_banned = clients[i].is_banned;
                    break;
                }
            }

            if (is_sender_banned)
            {
                // 发送禁言提示给发送者
                char ban_msg[256] = "[系统] 您已被禁言";
                int ban_len = strlen(ban_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", ban_len, REG_MSG, ban_msg);
                write(confd, send_buf, ban_len + 8);
                continue;
            }

            len = strlen(temp_buf); // 修复：重新计算实际字符串长度
            send_message(send_buf, temp_buf, len, REG_MSG); // 修复：使用正确的type值
            write_log(temp_buf);
        }

        //如果是私发信息，则只转发给被@的那个人
        else if (type == PRIV_MSG)
        {
            memset(temp_buf, 0, sizeof(temp_buf));

            ret = readn(confd, temp_buf, len);
            if (ret <= 0)
            {
                clear_clientfd(confd);
                pthread_exit(NULL);
            }

            // 检查发送者是否被禁言
            int is_sender_banned = 0;
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd == confd)
                {
                    is_sender_banned = clients[i].is_banned;
                    break;
                }
            }

            if (is_sender_banned)
            {
                // 发送禁言提示给发送者
                char ban_msg[256] = "[系统] 您已被禁言";
                int ban_len = strlen(ban_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", ban_len, REG_MSG, ban_msg);
                write(confd, send_buf, ban_len + 8);
                continue;
            }

            // 解析私聊消息格式: "目标用户名:消息内容"
            char* colon_pos = strchr(temp_buf, ':');
            if (colon_pos != NULL)
            {
                *colon_pos = '\0';
                char* target_user = temp_buf;
                char* message = colon_pos + 1;

                // 检查目标用户是否存在
                int target_exists = 0;
                char sender_name[32] = { 0 };
                for (int i = 0; i < size; i++)
                {
                    if (clients[i].user_fd != 0)
                    {
                        if (strcmp(clients[i].user_name, target_user) == 0)
                        {
                            target_exists = 1;
                        }
                    }
                    // 找到发送者的用户名
                    if (clients[i].user_fd == confd)
                    {
                        strcpy(sender_name, clients[i].user_name);
                    }
                }

                if (target_exists)
                {
                    // 发送给目标用户 - 使用PRIV_MSG类型
                    send_private_message(send_buf, message, strlen(message), target_user);

                    // 给发送者发送确认消息
                    char confirm_msg[256];
                    snprintf(confirm_msg, sizeof(confirm_msg), "[系统] 私聊消息已发送给 %s", target_user);
                    snprintf(send_buf, 1024, "%04d%04d%s", (int)strlen(confirm_msg), REG_MSG, confirm_msg);
                    write(confd, send_buf, strlen(confirm_msg) + 8);

                    // 记录日志
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), "私聊: %s -> %s: %s", sender_name, target_user, message);
                    printf("%s\n", log_msg);
                    write_log(log_msg);
                }
                else
                {
                    // 目标用户不存在，发送系统提示给发送者
                    char error_msg[256];
                    snprintf(error_msg, sizeof(error_msg), "[系统] 用户%s已下线或不存在", target_user);
                    snprintf(send_buf, 1024, "%04d%04d%s", (int)strlen(error_msg), REG_MSG, error_msg);
                    write(confd, send_buf, strlen(error_msg) + 8);

                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), "私聊失败: %s -> %s(用户已下线或不存在)", sender_name, target_user);
                    printf("%s\n", log_msg);
                    write_log(log_msg);
                }
            }
        }

        // 处理禁言命令
        else if (type == BAN_MSG)
        {
            memset(temp_buf, 0, sizeof(temp_buf));

            ret = readn(confd, temp_buf, len);
            if (ret <= 0)
            {
                clear_clientfd(confd);
                pthread_exit(NULL);
            }

            // 检查发送者是否为管理员
            int is_admin = 0;
            char admin_name[32] = { 0 };
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd == confd)
                {
                    is_admin = clients[i].is_admin;
                    strcpy(admin_name, clients[i].user_name);
                    break;
                }
            }

            if (!is_admin)
            {
                // 不是管理员，发送错误消息
                char error_msg[256] = "[系统] 只有管理员才能使用禁言功能";
                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, REG_MSG, error_msg);
                write(confd, send_buf, error_len + 8);
                continue;
            }

            // temp_buf 包含要禁言的用户名
            char* target_user = temp_buf;
            int target_found = 0;

            // 查找目标用户并禁言
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd != 0 && strcmp(clients[i].user_name, target_user) == 0)
                {
                    if (clients[i].is_admin)
                    {
                        // 不能禁言管理员
                        char error_msg[256] = "[系统] 不能禁言管理员";
                        int error_len = strlen(error_msg);
                        snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, REG_MSG, error_msg);
                        write(confd, send_buf, error_len + 8);
                    }
                    else
                    {
                        clients[i].is_banned = 1;
                        target_found = 1;

                        // 给管理员发送确认消息
                        char confirm_msg[256];
                        snprintf(confirm_msg, sizeof(confirm_msg), "[系统] 您已禁言用户 %s", target_user);
                        int confirm_len = strlen(confirm_msg);
                        snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", confirm_len, REG_MSG, confirm_msg);
                        write(confd, send_buf, confirm_len + 8);

                        // 给被禁言用户发送通知
                        char ban_notify[256];
                        snprintf(ban_notify, sizeof(ban_notify), "[系统] 您已被管理员 %s 禁言", admin_name);
                        int notify_len = strlen(ban_notify);
                        snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", notify_len, REG_MSG, ban_notify);
                        write(clients[i].user_fd, send_buf, notify_len + 8);

                        // 记录日志
                        char log_msg[512];
                        snprintf(log_msg, sizeof(log_msg), "管理员 %s 禁言了用户 %s", admin_name, target_user);
                        printf("%s\n", log_msg);
                        write_log(log_msg);
                    }
                    break;
                }
            }

            if (!target_found)
            {
                // 用户不存在
                char error_msg[256];
                snprintf(error_msg, sizeof(error_msg), "[系统] 用户 %s 不存在或已离线", target_user);
                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, REG_MSG, error_msg);
                write(confd, send_buf, error_len + 8);
            }
        }

        // 处理解除禁言命令
        else if (type == UNBAN_MSG)
        {
            memset(temp_buf, 0, sizeof(temp_buf));

            ret = readn(confd, temp_buf, len);
            if (ret <= 0)
            {
                clear_clientfd(confd);
                pthread_exit(NULL);
            }

            // 检查发送者是否为管理员
            int is_admin = 0;
            char admin_name[32] = { 0 };
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd == confd)
                {
                    is_admin = clients[i].is_admin;
                    strcpy(admin_name, clients[i].user_name);
                    break;
                }
            }

            if (!is_admin)
            {
                // 不是管理员，发送错误消息
                char error_msg[256] = "[系统] 只有管理员才能使用解除禁言功能";
                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, REG_MSG, error_msg);
                write(confd, send_buf, error_len + 8);
                continue;
            }

            // temp_buf 包含要解除禁言的用户名
            char* target_user = temp_buf;
            int target_found = 0;

            // 查找目标用户并解除禁言
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd != 0 && strcmp(clients[i].user_name, target_user) == 0)
                {
                    clients[i].is_banned = 0;
                    target_found = 1;

                    // 给管理员发送确认消息
                    char confirm_msg[256];
                    snprintf(confirm_msg, sizeof(confirm_msg), "[系统] 您已解除用户 %s 的禁言", target_user);
                    int confirm_len = strlen(confirm_msg);
                    snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", confirm_len, REG_MSG, confirm_msg);
                    write(confd, send_buf, confirm_len + 8);

                    // 给解除禁言用户发送通知
                    char unban_notify[256];
                    snprintf(unban_notify, sizeof(unban_notify), "[系统] 您的禁言已被管理员 %s 解除", admin_name);
                    int notify_len = strlen(unban_notify);
                    snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", notify_len, REG_MSG, unban_notify);
                    write(clients[i].user_fd, send_buf, notify_len + 8);

                    // 记录日志
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), "管理员 %s 解除了用户 %s 的禁言", admin_name, target_user);
                    printf("%s\n", log_msg);
                    write_log(log_msg);
                    break;
                }
            }

            if (!target_found)
            {
                // 用户不存在
                char error_msg[256];
                snprintf(error_msg, sizeof(error_msg), "[系统] 用户 %s 不存在或已离线", target_user);
                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, REG_MSG, error_msg);
                write(confd, send_buf, error_len + 8);
            }
        }

        // 处理踢出用户命令
        else if (type == KICK_MSG)
        {
            memset(temp_buf, 0, sizeof(temp_buf));

            ret = readn(confd, temp_buf, len);
            if (ret <= 0)
            {
                clear_clientfd(confd);
                pthread_exit(NULL);
            }

            // 检查发送者是否为管理员
            int is_admin = 0;
            char admin_name[32] = { 0 };
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd == confd)
                {
                    is_admin = clients[i].is_admin;
                    strcpy(admin_name, clients[i].user_name);
                    break;
                }
            }

            if (!is_admin)
            {
                // 不是管理员，发送错误消息
                char error_msg[256] = "[系统] 只有管理员才能踢出用户";
                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, REG_MSG, error_msg);
                write(confd, send_buf, error_len + 8);
                continue;
            }

            // temp_buf 包含要踢出的用户名
            char* target_user = temp_buf;
            int target_found = 0;
            int target_fd = -1;

            // 查找目标用户
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd != 0 && strcmp(clients[i].user_name, target_user) == 0)
                {
                    if (clients[i].is_admin)
                    {
                        // 不能踢出管理员
                        char error_msg[256] = "[系统] 不能踢出管理员";
                        int error_len = strlen(error_msg);
                        snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, REG_MSG, error_msg);
                        write(confd, send_buf, error_len + 8);
                        target_found = 1; // 设置为已找到，避免发送不存在消息
                    }
                    else
                    {
                        target_found = 1;
                        target_fd = clients[i].user_fd;

                        // 给管理员发送确认消息
                        char confirm_msg[256];
                        snprintf(confirm_msg, sizeof(confirm_msg), "[系统] 您已将 %s 踢出聊天室", target_user);
                        int confirm_len = strlen(confirm_msg);
                        snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", confirm_len, REG_MSG, confirm_msg);
                        write(confd, send_buf, confirm_len + 8);

                        // 给被踢出用户发送通知
                        char kick_notify[256] = "[系统] 您已被踢出聊天室,1秒后断开连接";
                        int notify_len = strlen(kick_notify);
                        snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", notify_len, KICK_MSG, kick_notify);
                        write(target_fd, send_buf, notify_len + 8);

                        // 向其他用户广播踢出消息
                        char broadcast_msg[256];
                        snprintf(broadcast_msg, sizeof(broadcast_msg), "[系统] %s 被踢出聊天室", target_user);
                        int broadcast_len = strlen(broadcast_msg);
                        for (int j = 0; j < size; j++)
                        {
                            if (clients[j].user_fd != 0 && clients[j].user_fd != confd && clients[j].user_fd != target_fd)
                            {
                                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", broadcast_len, REG_MSG, broadcast_msg);
                                write(clients[j].user_fd, send_buf, broadcast_len + 8);
                            }
                        }

                        // 记录日志
                        char log_msg[512];
                        snprintf(log_msg, sizeof(log_msg), "管理员 %s 踢出了用户 %s", admin_name, target_user);
                        printf("%s\n", log_msg);
                        write_log(log_msg);

                        // 1秒后关闭连接
                        sleep(1);
                        clear_clientfd(target_fd);
                    }
                    break;
                }
            }

            if (!target_found)
            {
                // 用户不存在
                char error_msg[256];
                snprintf(error_msg, sizeof(error_msg), "[系统] 用户 %s 不存在或已离线", target_user);
                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, REG_MSG, error_msg);
                write(confd, send_buf, error_len + 8);
            }
        }

        //从服务端拉取文件
        else if (type == FILE_PULL)
        {
            memset(temp_buf, 0, sizeof(temp_buf));

            ret = readn(confd, temp_buf, len);
            if (ret <= 0)
            {
                clear_clientfd(confd);
                pthread_exit(NULL);
            }

            // temp_buf 现在包含请求的文件名
            char filename[256];
            strncpy(filename, temp_buf, sizeof(filename) - 1);
            filename[sizeof(filename) - 1] = '\0';

            // 构建完整的文件路径
            char filepath[512];
            snprintf(filepath, sizeof(filepath), "%s/%s", FILEPATH, filename);

            printf("客户端(fd:%d)请求下载文件: %s\n", confd, filename);

            // 检查文件是否存在
            struct stat file_stat;
            if (stat(filepath, &file_stat) == -1)
            {
                // 文件不存在，发送错误消息
                char error_msg[300];
                snprintf(error_msg, sizeof(error_msg), "ERROR:文件'%s'不存在", filename);

                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, FILE_PULL, error_msg);
                write(confd, send_buf, error_len + 8);

                printf("文件不存在: %s\n", filepath);

                // 记录日志
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), "文件下载失败: %s (文件不存在)", filename);
                write_log(log_msg);
                continue;
            }


            // 创建传输线程参数字符串
            char* param_str = malloc(1024);
            if (param_str == NULL)
            {
                char error_msg[256];
                snprintf(error_msg, sizeof(error_msg), "ERROR:服务器内存不足，无法处理文件传输");

                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, FILE_PULL, error_msg);
                write(confd, send_buf, error_len + 8);

                printf("内存分配失败\n");
                continue;
            }

            // 格式：客户端fd:文件名:文件路径:文件大小
            snprintf(param_str, 1024, "%d:%s:%s:%ld", confd, filename, filepath, file_stat.st_size);

            // 创建文件传输线程
            pthread_t transfer_thread;
            if (pthread_create(&transfer_thread, NULL, file_transfer_thread, param_str) != 0)
            {
                char error_msg[256];
                snprintf(error_msg, sizeof(error_msg), "ERROR:服务器忙，无法创建传输线程");

                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, FILE_PULL, error_msg);
                write(confd, send_buf, error_len + 8);

                printf("创建传输线程失败: %s\n", filename);
                free(param_str);
                continue;
            }

            printf("为文件 %s 创建传输线程成功\n", filename);
        }


        else if (type == FILE_PUSH)
        {
            memset(temp_buf, 0, sizeof(temp_buf));

            ret = readn(confd, temp_buf, len);
            if (ret <= 0)
            {
                clear_clientfd(confd);
                pthread_exit(NULL);
            }

            // temp_buf 现在包含要上传的文件名
            char filename[256];
            strncpy(filename, temp_buf, sizeof(filename) - 1);
            filename[sizeof(filename) - 1] = '\0';

            printf("客户端(fd:%d)请求上传文件: %s\n", confd, filename);

            // 构建完整的文件路径
            char filepath[512];
            snprintf(filepath, sizeof(filepath), "%s/%s", FILEPATH, filename);

            // 检查文件是否已存在
            struct stat file_stat;
            if (stat(filepath, &file_stat) == 0)
            {
                printf("文件已存在，将被覆盖: %s\n", filename);
            }

            // 创建文件
            int file_fd = open(filepath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (file_fd == -1)
            {
                printf("文件创建失败: %s\n", filepath);
                char error_msg[256];
                snprintf(error_msg, sizeof(error_msg), "ERROR:服务器无法创建文件");
                int error_len = strlen(error_msg);
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", error_len, FILE_PUSH, error_msg);
                write(confd, send_buf, error_len + 8);
                continue;
            }

            // 获取客户端用户名
            char client_name[32] = "未知用户";
            for (int i = 0; i < size; i++)
            {
                if (clients[i].user_fd == confd && strlen(clients[i].user_name) > 0)
                {
                    strncpy(client_name, clients[i].user_name, sizeof(client_name) - 1);
                    client_name[sizeof(client_name) - 1] = '\0';
                    break;
                }
            }

            // 发送确认消息给客户端
            char confirm_msg[256];
            snprintf(confirm_msg, sizeof(confirm_msg), "服务器准备接收文件");
            int confirm_len = strlen(confirm_msg);
            snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", confirm_len, FILE_PUSH, confirm_msg);
            write(confd, send_buf, confirm_len + 8);

            printf("开始接收来自用户 %s 的文件 %s\n", client_name, filename);

            // 直接在这里接收文件数据，不创建新线程
            char recv_buf[1024] = { 0 };
            char data_buf[1016] = { 0 };
            int file_len = -1, file_type = -1;

            while (1)
            {
                memset(recv_buf, 0, sizeof(recv_buf));
                memset(data_buf, 0, sizeof(data_buf));

                // 读取消息头
                ret = readn(confd, recv_buf, 8);
                if (ret <= 0)
                {
                    printf("文件接收中断: %s\n", filename);
                    close(file_fd);
                    break;
                }

                sscanf(recv_buf, "%4d%4d", &file_len, &file_type);

                if (file_type == FILEDATA)
                {
                    if (file_len == 0)
                    {
                        // 文件传输完成
                        printf("文件 %s <- %s 接收完成\n", filename, client_name);

                        // 发送完成消息给客户端
                        char complete_msg[256];
                        snprintf(complete_msg, sizeof(complete_msg), "文件上传完成");
                        int complete_len = strlen(complete_msg);
                        snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", complete_len, FILE_PUSH, complete_msg);
                        write(confd, send_buf, complete_len + 8);

                        // 记录日志
                        char log_msg[512];
                        snprintf(log_msg, sizeof(log_msg), "文件接收完成: %s <- %s",  filename,client_name);
                        write_log(log_msg);
                        break;
                    }

                    // 读取文件数据
                    ret = readn(confd, data_buf, file_len);
                    if (ret <= 0)
                    {
                        printf("文件数据读取失败: %s\n", filename);
                        break;
                    }

                    // 写入文件
                    int write_ret = write(file_fd, data_buf, ret);
                    if (write_ret != ret)
                    {
                        printf("文件写入失败: %s (期望:%d, 实际:%d)\n", filename, ret, write_ret);
                        break;
                    }
                }
                else
                {
                    printf("接收到未知消息类型: %d (期望: %d)\n", file_type, FILEDATA);
                    break;
                }
            }

            close(file_fd);
        }
    }
}

int main(int argc, char const* argv[])
{
    // 初始化服务器
    server_init(10086);

    int i;
    int confd = -1;
    struct sockaddr_in client_addr;
    socklen_t len = sizeof(client_addr);

    printf("等待客户端连接...\n");

    while (1)
    {
        // 接受客户端连接
        confd = accept(sockfd, (struct sockaddr*)&client_addr, &len);
        if (confd == -1)
        {
            perror("accept error");
            continue;
        }

        printf("接受到新的客户端连接,IP: %s\n", inet_ntoa(client_addr.sin_addr));

        //判断一下是否能够加入群聊(群聊人数是否达到上限)
        for (i = 0; i < size; i++)
        {
            if (clients[i].user_fd == 0)
            {
                // 设置基本信息，用户名稍后通过第一条消息获取
                clients[i].user_fd = confd;
                strcpy(clients[i].user_ip, inet_ntoa(client_addr.sin_addr));
                strcpy(clients[i].user_name, ""); // 暂时为空，等待客户端发送用户名
                clients[i].is_admin = 0;    // 初始化为普通用户
                clients[i].is_banned = 0;   // 初始化为未禁言

                // 创建线程处理连接
                pthread_t pid;
                pthread_create(&pid, NULL, server_pthread, (void*)(long)confd);
                break;
            }
        }

        if (size == i) //人数已经达到了上限
        {
            //消息结构: 消息头 + 消息体
            //消息头: 消息体长度(4字节) + 消息类型(4字节)
            char temp_buf[512] = { 0 }; //辅助缓冲区
            char send_buf[1024] = { 0 }; //需要发送的数据对应的缓冲区

            //封装消息体
            sprintf(temp_buf, "当前群聊人数已经到达上限");
            len = strlen(temp_buf); //计算实际消息长度
            send_message(send_buf, temp_buf, len, REG_MSG);
            write_log(temp_buf);
            sleep(1);
            close(confd);
        }
    }

    // 程序结束前的清理工作
    close(sockfd);
    write_log("聊天室服务器关闭");

    return 0;
}