#ifndef INCLUDE_H
#define INCLUDE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <sqlite3.h>
#include "public.h"


#define DB_PATH "../data/user.db"
#define FILEPATH "../data/files"            //服务端文件地址
#define DOWNLOAD_PATH "../data/download"    //文件下载地址（本地地址）


// 消息类型
enum MSGTYPE
{
    REG_MSG,    // 普通聊天消息
    QUIT_MSG,   // 退出聊天室消息
    PRIV_MSG,   // 私聊消息
    FILE_PULL,  // 文件拉取请求   
    FILE_PUSH,  // 文件推送请求
    FILENAME,   // 文件传输时->文件名
    FILEDATA,   // 文件数据
    BAN_MSG,    // 禁言消息
    UNBAN_MSG,  // 解除禁言消息
    KICK_MSG,   // 踢出聊天室消息
};


#endif // INCLUDE_H