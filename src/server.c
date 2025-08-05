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
                        printf("用户 %s(fd:%d) 注册成功\n", username, confd);
                        break;
                    }
                }
                first_message = 0; // 标记已处理第一条消息
                continue; // 不转发注册消息
            }

            first_message = 0; // 确保后续消息不再检查用户名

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

            // 解析私聊消息格式: "目标用户名:消息内容"
            char* colon_pos = strchr(temp_buf, ':');
            if (colon_pos != NULL)
            {
                *colon_pos = '\0';
                char* target_user = temp_buf;
                char* message = colon_pos + 1;

                // 检查目标用户是否存在
                int target_exists = 0;
                for (int i = 0; i < size; i++)
                {
                    if (clients[i].user_fd != 0 && strcmp(clients[i].user_name, target_user) == 0)
                    {
                        target_exists = 1;
                        break;
                    }
                }

                if (target_exists)
                {
                    // 发送给目标用户 - 使用PRIV_MSG类型
                    send_private_message(send_buf, message, strlen(message), target_user);

                    // 找到发送者的用户名，给发送者一个确认回复
                    char sender_name[32] = {0};
                    for (int i = 0; i < size; i++)
                    {
                        if (clients[i].user_fd == confd)
                        {
                            strcpy(sender_name, clients[i].user_name);
                            break;
                        }
                    }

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

                    // 记录日志
                    char sender_name[32] = {0};
                    for (int i = 0; i < size; i++)
                    {
                        if (clients[i].user_fd == confd)
                        {
                            strcpy(sender_name, clients[i].user_name);
                            break;
                        }
                    }
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), "私聊失败: %s -> %s(用户已下线或不存在)", sender_name, target_user);
                    printf("%s\n", log_msg);
                    write_log(log_msg);
                }
            }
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