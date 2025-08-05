#include "include.h"

int sockfd = -1;

void init_client(int port)
{
    // 1、创建通信节点(通信设备)
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd == -1)
    {
        perror("socket error");
        exit(1);
    }

    // 2、向服务端发起连接
    //配置服务端的通信地址
    struct sockaddr_in addr;
    addr.sin_family = AF_INET; //协议族
    addr.sin_port = htons(port); //端口号
    addr.sin_addr.s_addr = inet_addr(IP); //服务端的通信地址
    //连接服务端
    int ret = connect(sockfd, (struct sockaddr*)&addr, sizeof(addr));
    if (ret == -1)
    {
        perror("connect error");
        exit(1);
    }
}

//接收转发信息线程函数
void* recv_pthread(void* arg)
{
    //分离该线程，线程结束自动回收资源
    pthread_detach(pthread_self());

    char buf[1024] = { 0 }; // 增大缓冲区
    int len = -1, type = -1, ret = -1;
    while (1)
    {
        len = -1;
        type = -1;
        memset(buf, 0, sizeof(buf)); //清空buf

        //读取消息头
        ret = readn(sockfd, buf, 8);
        if (ret <= 0)
        {
            //读取失败或者断开连接
            close(sockfd);
            exit(1);
        }
        sscanf(buf, "%4d%4d", &len, &type);

        if (type == REG_MSG || type == PRIV_MSG) // 支持私聊消息接收
        {
            memset(buf, 0, sizeof(buf)); //清空buf

            //读取消息体
            ret = readn(sockfd, buf, len);
            if (ret <= 0)
            {
                //读取失败或者断开连接
                close(sockfd);
                exit(1);
            }
            
            // 根据消息类型显示不同的格式
            if (type == PRIV_MSG)
            {
                printf("[私聊] %s\n", buf);
            }
            else
            {
                printf("%s\n", buf);
            }
            printf(">");
            fflush(stdout);
        }
    }
}

void connect_handle()
{
    //开一个线程用来接收服务端转发过来的消息
    pthread_t pid;
    pthread_create(&pid, NULL, recv_pthread, NULL);

    //消息结构: 消息头 + 消息体
   //消息头: 消息体长度(4字节) + 消息类型(4字节)
    int len = -1, type = -1;
    char temp_buf[512] = { 0 }; //辅助缓冲区，减小以留出足够空间给格式化
    char send_buf[1024] = { 0 }; //需要发送的数据对应的缓冲区

    time(&now_time);
    char* time_str = ctime(&now_time);
    time_str[strlen(time_str) - 1] = '\0';  //去除换行符

    //封装消息体
    sprintf(temp_buf, "[%s]%s 加入了聊天室", time_str, name);
    //消息头
    len = strlen(temp_buf);
    type = REG_MSG;
    //把消息头和消息体进行拼装，组成真正需要发送的数据
    snprintf(send_buf, sizeof(send_buf), "%4d%4d%s", len, type, temp_buf);
    //把进入聊天室的消息发送给服务端，服务端进行转发和记录
    write(sockfd, send_buf, strlen(send_buf));
    
    printf(">");
    fflush(stdout);
    
    while (1)
    {
        len = -1, type = -1;
        //清空所有用到的缓冲区
        memset(temp_buf, 0, sizeof(temp_buf));
        memset(send_buf, 0, sizeof(send_buf));

        //接收终端的数据
        fgets(temp_buf, sizeof(temp_buf), stdin);
        temp_buf[strcspn(temp_buf, "\n")] = '\0';
        printf("\033[1A\033[2K"); // 清除上一行

        if (strlen(temp_buf) == 0)
        {
            // 什么都没输入，继续等待
            printf(">");
            fflush(stdout);
            continue;
        }
        
        //如果输入的信息是: quit
        if (strncmp(temp_buf, "quit", 4) == 0)
        {
            //把"XXX退出聊天室"的消息发送给服务端  消息类型: MSGQUIT
            memset(temp_buf, 0, sizeof(temp_buf));
            //消息体 - 不包含时间戳
            snprintf(temp_buf, sizeof(temp_buf), "[%s]%s 退出了聊天室", time_str, name);
            //消息头
            len = strlen(temp_buf);
            type = QUIT_MSG; //退出消息
            //把消息头和消息体进行拼装，组成真正需要发送的数据
            snprintf(send_buf, sizeof(send_buf), "%4d%4d%s", len, type, temp_buf);
            //把退出聊天室的消息发送给服务端，服务端进行转发和记录
            write(sockfd, send_buf, strlen(send_buf));

            sleep(1);
            close(sockfd);
            exit(0);
        }
        else if (temp_buf[0] == '@')  // 私聊消息
        {
            // 解析 @用户名 消息内容
            char* space_pos = strchr(temp_buf, ' ');
            if (space_pos != NULL)
            {
                *space_pos = '\0';  // 分割字符串
                char* target_user = temp_buf + 1;  // 跳过@符号
                char* message = space_pos + 1;
                
                // 创建完整的私聊消息
                char private_message[504] = { 0 };
                snprintf(private_message, sizeof(private_message), "%s: %s", name, message);
                
                // 创建发送缓冲区，格式: 目标用户名:消息内容
                char full_message[512] = { 0 };
                snprintf(full_message, sizeof(full_message), "%s:%s", target_user, private_message);
                
                len = strlen(full_message);
                type = PRIV_MSG;
                
                snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", len, type, full_message);
                write(sockfd, send_buf, len + 8);
                
                printf("[私聊] 发送给 %s: %s\n", target_user, message);
                printf(">");
                fflush(stdout);
            }
            else
            {
                printf("私聊请使用: @用户名 消息内容\n");
                printf(">");
                fflush(stdout);
            }
        }
        else if(strncmp(temp_buf, "upload ", 7) == 0)
        {

        }
        else if (strncmp(temp_buf, "download ", 9) == 0)
        {
            
        }
        

        //普通消息
        else
        {
            // 如:如果输入的信息是: hello
            // 把"XXX:hello"的消息发送给服务端  消息类型: MSGDATA
            char buf[800] = { 0 }; // 减小缓冲区以确保有足够空间
            
            snprintf(buf, sizeof(buf), "%s: %s", name, temp_buf);
            //消息头
            len = strlen(buf);
            type = REG_MSG; //普通消息
            //把消息头和消息体进行拼装，组成真正需要发送的数据
            snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", len, type, buf);
            //把普通消息发送给服务端，服务端进行转发和记录
            write(sockfd, send_buf, strlen(send_buf));
            
            printf(">");
            fflush(stdout);
        }
    }
}

int main(int argc, char const* argv[])
{
    //输入用户名
    printf("请输入你的用户名: ");
    fflush(stdout);
    scanf("%s", name);
    getchar(); // 清除输入缓冲区中的换行符

    //输出一些提示信息
    printf("\n========================\n");
    printf("欢迎 %s 加入XXX聊天室\n", name);
    printf("输入 quit 可以退出聊天室\n");
    printf("输入 @用户名 即可私聊对方\n");
    printf("========================\n\n");

    //连接服务端
    init_client(10086);

    //连接成功后立即发送用户名给服务器
    char send_buf[100] = {0};
    int len = strlen(name) + 5; // "USER:" + name 的长度
    snprintf(send_buf, sizeof(send_buf), "%04d%04dUSER:%s", len, REG_MSG, name);
    write(sockfd, send_buf, len + 8);

    //进入群聊之后，开始接收群聊信息并且可以发送信息
    connect_handle();

    //断开连接
    close(sockfd);

    return 0;
}