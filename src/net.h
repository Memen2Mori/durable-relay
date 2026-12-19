#ifndef NET_H
#define NET_H

#include <netinet/in.h>

/*
 * 尝试建立一次 TCP 连接：不重试、不阻塞等待、失败不打印日志。
 * 成功返回 socket fd（调用方负责 close），失败返回 -1。
 */
int try_connect(const struct sockaddr_in *addr);

#endif
