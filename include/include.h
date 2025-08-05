#ifndef INCLUDE_H
#define INCLUDE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include "public.h"


// 消息类型
enum MSGTYPE
{
    REG_MSG,    // 普通聊天消息
    QUIT_MSG,   // 退出聊天室消息
    PRIV_MSG,   //私聊消息
    FILE_NAME,
    FILE_DATA,
};


#endif // INCLUDE_H

