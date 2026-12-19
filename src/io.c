#include "io.h"

#include <sys/socket.h>     /* send */
#include <unistd.h>         /* write */

size_t send_all(int fd, const void *buf, size_t len)
{
    const char *p = (const char *)buf;
    size_t sent = 0;

    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, 0);
        if (n <= 0) break;          /* 失败 or 异常，返回已发量 */
        sent += (size_t)n;
    }
    return sent;
}

size_t write_all(int fd, const void *buf, size_t len)
{
    const char *p = (const char *)buf;
    size_t done = 0;

    while (done < len) {
        ssize_t n = write(fd, p + done, len - done);
        if (n <= 0) break;
        done += (size_t)n;
    }
    return done;
}
