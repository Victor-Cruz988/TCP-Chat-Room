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
    char temp_buf[492] = { 0 }; //辅助缓冲区
    char send_buf[500] = { 0 }; //需要发送的数据对应的缓冲区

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
            printf("客户端 %d 退出聊天室\n", confd);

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
            len = strlen(temp_buf); // 修复：重新计算实际字符串长度
            send_message(send_buf, temp_buf, len, REG_MSG); // 修复：使用正确的type值
            write_log(temp_buf);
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
            if (clientfds[i] == 0)
            {
                clientfds[i] = confd;//成功加入群聊
                //处理连接
                //创建一个线程用于处理连接
                pthread_t pid;
                pthread_create(&pid, NULL, server_pthread, (void*)(long)confd);
                // printf("-----------%d---------%s---------\n", __LINE__, __FUNCTION__);
                break;
            }
        }

        if (size == i) //人数已经达到了上限
        {
            //消息结构: 消息头 + 消息体
            //消息头: 消息体长度(4字节) + 消息类型(4字节)
            char temp_buf[492] = { 0 }; //辅助缓冲区
            char send_buf[500] = { 0 }; //需要发送的数据对应的缓冲区

            //封装消息体
            sprintf(temp_buf, "当前群聊人数已经到达上限");
            len = strlen(temp_buf); // 修复：计算实际消息长度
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