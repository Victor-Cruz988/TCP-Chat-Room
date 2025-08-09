#ifndef PUBLIC_H
#define PUBLIC_H

typedef struct user
{
    char user_name[32];
    int user_fd;
    char user_ip[16];
    int is_admin;       // 是否为管理员 1-是 0-否
    int is_banned;      // 是否被禁言 1-是 0-否
} USER;

extern USER clients[10];

int readn(int confd, char* buf, int len);
void write_log(const char* message);
void send_message(char *send_buf, char *temp_buf, int len, int type);
void send_private_message(char *send_buf, char *temp_buf, int len, const char* target_user);
void clear_clientfd(int confd);

extern char* IP;
extern char name[30];
extern int clientfds[10];
extern int size;
extern time_t now_time;

#endif