#include "include.h"

int sockfd = -1;

//客户端初始化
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

//文件上传线程
void* file_upload_thread(void* arg)
{
    pthread_detach(pthread_self());

    char* filepath = (char*)arg;

    // 等待服务器响应确认消息
    sleep(1);

    // 打开文件
    int fd = open(filepath, O_RDONLY);
    if (fd == -1)
    {
        printf("[系统] 无法打开文件: %s\n", filepath);
        free(filepath);
        pthread_exit(NULL);
    }

    char send_buf[1024] = { 0 };
    char read_buf[1016] = { 0 };
    int ret = -1;

    printf("[系统] 开始上传文件数据...\n");

    while (1)
    {
        memset(send_buf, 0, sizeof(send_buf));
        memset(read_buf, 0, sizeof(read_buf));

        ret = read(fd, read_buf, sizeof(read_buf));
        if (ret < 0)
        {
            printf("[系统] 文件读取失败\n");
            break;
        }

        // 发送文件数据
        sprintf(send_buf, "%4d%4d", ret, FILEDATA);
        if (ret > 0)
        {
            memcpy(send_buf + 8, read_buf, ret);
        }
        write(sockfd, send_buf, ret + 8);

        if (ret == 0) // 文件读取完毕
        {
            printf("[系统] 文件数据发送完成\n");
            break;
        }
    }

    close(fd);
    free(filepath);
    pthread_exit(NULL);
}

//接收转发信息线程函数
void* recv_pthread(void* arg)
{
    //分离该线程，线程结束自动回收资源
    pthread_detach(pthread_self());

    char buf[1024] = { 0 }; // 增大缓冲区
    int len = -1, type = -1, ret = -1;
    int pull_fd = -1;
    int pull_ret = -1;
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

         // 接收普通消息或私聊消息
        if (type == REG_MSG || type == PRIV_MSG)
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

        // 收到被踢出的消息退出程序
        if (type == KICK_MSG)
        {
            memset(buf, 0, sizeof(buf));

            // 读取踢出消息
            ret = readn(sockfd, buf, len);
            if (ret <= 0)
            {
                close(sockfd);
                exit(1);
            }

            printf("\n%s\n", buf);
            fflush(stdout);

            // 关闭连接并退出整个程序
            sleep(1);
            close(sockfd);
            exit(0);  // 直接退出整个程序
        }

        else if (type == FILE_PULL)
        {
            memset(buf, 0, sizeof(buf));

            // 读取响应消息
            ret = readn(sockfd, buf, len);
            if (ret <= 0)
            {
                close(sockfd);
                exit(1);
            }

            // 检查是否是错误消息（以"ERROR:"开头）
            if (strncmp(buf, "ERROR:", 6) == 0)
            {
                printf("[系统] %s\n", buf + 6);  // 显示错误信息，跳过"ERROR:"前缀

            }
            printf(">");
            fflush(stdout);
        }
        else if (type == FILE_PUSH)
        {
            memset(buf, 0, sizeof(buf));

            // 读取响应消息
            ret = readn(sockfd, buf, len);
            if (ret <= 0)
            {
                close(sockfd);
                exit(1);
            }

            // 检查消息类型
            if (strncmp(buf, "ERROR:", 6) == 0)
            {
                printf("[系统] %s\n", buf + 6);  // 显示错误信息
            }
            else
            {
                printf("[系统] %s\n", buf);
            }
            printf(">");
            fflush(stdout);
        }

        else if (type == FILENAME)
        {
            memset(buf, 0, sizeof(buf));

            // 读取响应消息
            pull_ret = readn(sockfd, buf, len);
            if (ret <= 0)
            {
                close(sockfd);
                exit(1);
            }

            printf("[系统] 开始接收文件: %s \n", buf);

            // 构建完整的文件路径
            char filepath[1200];
            snprintf(filepath, sizeof(filepath), "%s/%s", DOWNLOAD_PATH, buf);

            // 创建文件
            pull_fd = open(filepath, O_RDWR | O_CREAT | O_TRUNC, 0777);
            if (pull_fd == -1)
            {
                perror("创建文件失败");
                continue;
            }
            printf(">");
            fflush(stdout);
        }
        else if (type == FILEDATA)
        {
            // 接收文件数据
            if (len == 0)
            {
                printf("[系统] 文件下载完成\n");
                close(pull_fd);
                pull_fd = -1;
                printf(">");
                fflush(stdout);
                continue;
            }
            memset(buf, 0, sizeof(buf));

            ret = readn(sockfd, buf, len);
            pull_ret = write(pull_fd, buf, ret);

            if (pull_ret < 0)
            {
                printf("[系统]文件下载失败\n");
                break;
            }
        }
    }
    return NULL;
}

//连接函数（识别终端关键字）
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

    //获取当前时间
    time(&now_time);
    // char* time_str = ctime(&now_time);
    // time_str[strlen(time_str) - 1] = '\0';  //去除换行符

    struct tm* tm_info = localtime(&now_time);
    char time_str[20] = { 0 };
    //time_str[strlen(time_str) - 1] = '\0'; // 去掉换行符
    strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", tm_info);

    //封装消息体
    sprintf(temp_buf, "[%s] %s 加入了聊天室", time_str, name);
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

        // 什么都没输入，继续等待
        if (strlen(temp_buf) == 0)
        {
            printf(">");
            fflush(stdout);
            continue;
        }

        //如果输入的信息是: quit
        else if (strncmp(temp_buf, "quit", 4) == 0)
        {
            //把"XXX退出聊天室"的消息发送给服务端  消息类型: MSGQUIT
            memset(temp_buf, 0, sizeof(temp_buf));
            //消息体
            snprintf(temp_buf, sizeof(temp_buf), "[%s] %s 退出了聊天室", time_str, name);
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

        // 私聊消息
        else if (temp_buf[0] == '@')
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

        // 管理员禁言命令
        else if (strncmp(temp_buf, "ban@", 4) == 0)
        {
            char* target_user = temp_buf + 4;  // 跳过"ban@"

            if (strlen(target_user) == 0)
            {
                printf("使用“ban@用户名”来禁言用户\n");
                printf(">");
                fflush(stdout);
                continue;
            }

            len = strlen(target_user);
            type = BAN_MSG;
            snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", len, type, target_user);
            write(sockfd, send_buf, len + 8);

            printf(">");
            fflush(stdout);
        }

        // 管理员解除禁言命令
        else if (strncmp(temp_buf, "unban@", 6) == 0)
        {
            char* target_user = temp_buf + 6;  // 跳过"unban@"

            if (strlen(target_user) == 0)
            {
                printf("使用“unban@用户名”来解除禁言\n");
                printf(">");
                fflush(stdout);
                continue;
            }

            len = strlen(target_user);
            type = UNBAN_MSG;
            snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", len, type, target_user);
            write(sockfd, send_buf, len + 8);

            printf(">");
            fflush(stdout);
        }

        // 管理员踢出用户命令
        else if (strncmp(temp_buf, "kick@", 5) == 0)
        {
            char* target_user = temp_buf + 5;  // 跳过"kick@"

            if (strlen(target_user) == 0)
            {
                printf("使用“kick@用户名”来踢出用户\n");
                printf(">");
                fflush(stdout);
                continue;
            }

            len = strlen(target_user);
            type = KICK_MSG;
            snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", len, type, target_user);
            write(sockfd, send_buf, len + 8);

            printf(">");
            fflush(stdout);
        }

        //查看文件列表
        else if (strncmp(temp_buf, "ls", 2) == 0)
        {
            //查看服务端文件列表
            if (strncmp(temp_buf, "ls -s", 5) == 0)
            {
                printf("----输入“pull 文件名”来下载----\n");
                DIR* file_dirp = opendir(FILEPATH);
                if (file_dirp == NULL)
                {
                    perror("open files error");
                    continue;
                }
                printf("<服务端>文件列表:\n");
                struct dirent* entry;
                while ((entry = readdir(file_dirp)) != NULL)
                {
                    // 忽略 "." 和 ".."
                    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                        continue;
                    printf("-%s\n", entry->d_name);
                }

            }
            else if (strncmp(temp_buf, "ls -l", 5) == 0)
            {
                printf("----输入“push 文件名”来上传----\n");
                DIR* file_dirp = opendir(DOWNLOAD_PATH);
                if (file_dirp == NULL)
                {
                    perror("open files error");
                    continue;
                }
                printf("-本地-文件列表:\n");
                struct dirent* entry;
                while ((entry = readdir(file_dirp)) != NULL)
                {
                    // 忽略 "." 和 ".."
                    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                        continue;
                    printf("-%s\n", entry->d_name);
                }

            }
            else
            {

                printf("使用 ls 查看文件列表\n");
                printf("-------------------------\n");
                printf("ls <-s> 查看服务端文件列表\n");
                printf("ls <-l> 查看本地文件列表\n");
                printf("-------------------------\n");
            }
            printf(">");
            fflush(stdout);
        }

        // 下载文件
        else if (strncmp(temp_buf, "pull ", 5) == 0)
        {

            char* filename = temp_buf + 5;  // 跳过"pull "

            // 去除文件名中的空格和换行符
            char* end = filename + strlen(filename) - 1;
            while (end > filename && (*end == ' ' || *end == '\n' || *end == '\r'))
            {
                *end = '\0';
                end--;
            }

            if (strlen(filename) == 0)
            {
                printf("使用“pull 文件名”来下载文件\n");
                printf(">");
                fflush(stdout);
                continue;
            }

            // 发送文件请求
            len = strlen(filename);
            type = FILE_PULL;
            snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", len, type, filename);
            write(sockfd, send_buf, len + 8);

            printf("正在请求下载文件: %s\n", filename);
            printf(">");
            fflush(stdout);
        }

        // 上传文件
        else if (strncmp(temp_buf, "push ", 5) == 0)
        {
            char* filename = temp_buf + 5;  // 跳过"push "

            // 去除文件名中的空格和换行符
            char* end = filename + strlen(filename) - 1;
            while (end > filename && (*end == ' ' || *end == '\n' || *end == '\r'))
            {
                *end = '\0';
                end--;
            }

            if (strlen(filename) == 0)
            {
                printf("使用“push 文件名”来上传文件\n");
                printf(">");
                fflush(stdout);
                continue;
            }

            // 构建完整的文件路径
            char filepath[1200];
            snprintf(filepath, sizeof(filepath), "%s/%s", DOWNLOAD_PATH, filename);

            // 检查文件是否存在
            struct stat file_stat;
            if (stat(filepath, &file_stat) == -1)
            {
                printf("文件不存在: %s\n", filename);
                printf(">");
                fflush(stdout);
                continue;
            }

            // 发送文件上传请求
            len = strlen(filename);
            type = FILE_PUSH;
            snprintf(send_buf, sizeof(send_buf), "%04d%04d%s", len, type, filename);
            write(sockfd, send_buf, len + 8);

            printf("正在请求上传文件: %s\n", filename);

            // 创建上传线程
            char* filepath_copy = malloc(strlen(filepath) + 1);
            if (filepath_copy != NULL)
            {
                strcpy(filepath_copy, filepath);
                pthread_t upload_thread;
                if (pthread_create(&upload_thread, NULL, file_upload_thread, filepath_copy) != 0)
                {
                    printf("[系统] 创建上传线程失败\n");
                    free(filepath_copy);
                }
            }
            else
            {
                printf("[系统] 内存分配失败\n");
            }

            printf(">");
            fflush(stdout);
        }

        //普通消息
        else
        {
            // 如:如果输入的信息是: hello
            // 把"XXX:hello"的消息发送给服务端  消息类型: RGE_MSG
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

int callback(void* arg, int column_num, char** column_value, char** column_name)
{
    int* found = (int*)arg;
    *found = 1;  // 找到匹配的用户
    return 0;
}

void register_account(sqlite3* db)
{
    char* errMSG = 0;

    char name[30] = { 0 };
    char passwd[30] = { 0 };
    char passwd_confirm[30] = { 0 };

    printf("请输入用户名: ");
    // fgets(name, sizeof(name) - 1, stdin);
    scanf("%s", name);
    while (1)
    {
        memset(passwd, 0, sizeof(passwd));
        memset(passwd_confirm, 0, sizeof(passwd_confirm));

        printf("请输入密码: ");
        // fgets(passwd, sizeof(passwd) - 1, stdin);
        scanf("%s", passwd);
        printf("请确认密码: ");
        // fgets(passwd_confirm, sizeof(passwd_confirm) - 1, stdin);
        scanf("%s", passwd_confirm);


        if (strcmp(passwd, passwd_confirm) == 0)
        {
            char write_command[200];
            sprintf(write_command, "INSERT INTO t_user VALUES('%s', '%s');", name, passwd);
            int rc = sqlite3_exec(db, write_command, NULL, NULL, &errMSG);
            if (rc != SQLITE_OK)
            {
                fprintf(stderr, "SQL error: %s\n", errMSG);
                sqlite3_free(errMSG);
                return;
            }
            else
            {
                printf("\n用户注册成功!\n");
                break;
            }
        }
        else
        {
            printf("\n两次输入的密码不一致!\n");
            continue;
        }
    }
}

void login_account(sqlite3* db)
{
    char* zErrMsg = 0;
    char username[30] = { 0 };  // 使用局部变量避免冲突
    char passwd[30] = { 0 };

    while (1)
    {
        memset(username, 0, sizeof(username));
        memset(passwd, 0, sizeof(passwd));

        printf("请输入用户名: ");
        scanf("%s", username);
        printf("请输入密码: ");
        scanf("%s", passwd);

        // 构建查询语句，同时验证用户名和密码
        char sql_command[200];
        sprintf(sql_command, "SELECT * FROM t_user WHERE username='%s' AND password='%s';", username, passwd);

        int found = 0;
        int rc = sqlite3_exec(db, sql_command, callback, (void*)&found, &zErrMsg);
        if (rc != SQLITE_OK)
        {
            fprintf(stderr, "SQL error: %s\n", zErrMsg);
            sqlite3_free(zErrMsg);
            return;
        }

        if (found)
        {
            printf("登录成功!\n");

            //将用户名复制到全局变量
            strcpy(name, username);

            //输出一些提示信息
            printf("\n================================\n");
            if (strncmp(username, "admin", 5) == 0)
            {
                printf("  欢迎管理员 %s 加入本聊天室\n", name);
                printf("  ban@用户名   - 禁言用户\n");
                printf("  unban@用户名 - 解除禁言\n");
                printf("  kick@用户名  - 踢出用户\n");
            }
            else
            {
                printf("  欢迎 %s 加入本聊天室\n", name);
            }
            printf("  输入<quit>可以退出聊天室\n");
            printf("  输入<@用户名 >即可私聊对方\n");
            printf("  输入ls <option> 查看文件列表\n");
            printf("================================\n\n");

            //连接服务端
            init_client(10086);

            //连接成功后立即发送用户名给服务器
            char send_buf[100] = { 0 };
            int len = strlen(name) + 5; // "USER:" + name 的长度
            snprintf(send_buf, sizeof(send_buf), "%04d%04dUSER:%s", len, REG_MSG, name);
            write(sockfd, send_buf, len + 8);

            //进入群聊之后，开始接收群聊信息并且可以发送信息
            connect_handle();
            break;
        }
        else
        {
            printf("帐号或密码错误!\n");
            continue;
        }
    }
}

int main(int argc, char const* argv[])
{
    sqlite3* db;
    int rc = 0;
    int op;

    rc = sqlite3_open(DB_PATH, &db);
    if (rc)
    {
        fprintf(stderr, "Can't open database: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return (1);
    }

    while (1)
    {
        printf("\n欢迎使用TCP聊天室\n");
        printf("======请选择======\n");
        printf("     1、注册\n");
        printf("     2、登录\n");
        printf("     3、退出\n");
        printf("==================\n");

        scanf("%d", &op);
        switch (op)
        {
        case 1:
        printf("=======注册=======\n");
            register_account(db);
            break;
        case 2:
        printf("=======登录=======\n");
            login_account(db);
            break;
        case 3:
        printf("=======感谢使用，再见=======\n");
            sqlite3_close(db);
            return 0;
        default:
            printf("请选择一个正确的选项\n");
            break;
        }
    }

    //断开连接
    sqlite3_close(db);
    close(sockfd);

    return 0;
}