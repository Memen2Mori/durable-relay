#ifndef IO_H
#define IO_H

#include <stddef.h>     /* size_t */

size_t send_all(int fd, const void *buf, size_t len);
size_t write_all(int fd, const void *buf, size_t len);

#endif
