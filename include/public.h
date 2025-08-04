#ifndef PUBLIC_H
#define PUBLIC_H

int readn(int confd, char* buf, int len);
void write_log(const char* message);
void send_message(char *send_buf, char *temp_buf, int len, int type);
void clear_clientfd(int confd);

extern char* IP;
extern char name[30];
extern int size;
extern int clientfds[10];
extern time_t now_time;

#endif