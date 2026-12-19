#include "pending.h"

#include <errno.h>        /* errno */
#include <string.h>       /* strerror */
#include <time.h>         /* clock_gettime, struct timespec, CLOCK_MONOTONIC */
#include <unistd.h>       /* lseek, read, ftruncate, fsync */

#include "logger.h"
#include "io.h"


int flush_pending(int sockfd, int pfd){

	struct timespec t0, t1;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	size_t total = 0;

	if(lseek(pfd, 0, SEEK_SET) == (off_t)-1){
		LOGE("flush_pending lseek 失败: %s", strerror(errno));
		return -1;
	}
//S11-2 begin
	while (1) {
		char tmp[1024];
		ssize_t n = read(pfd, tmp, sizeof(tmp));
		if (n < 0) {
			LOGE("读缓存失败: %s", strerror(errno));
			return -1;
		}else if(n == 0) break;

		size_t sent = send_all(sockfd, tmp, (size_t)n);
		total += sent;
		if (sent != (size_t)n) {
			LOGE("补发发送失败: %s", strerror(errno));
			return -1;
		}
	}
//S11-2 end	
	if(ftruncate(pfd, 0) < 0){
		LOGE("清空缓存失败: %s", strerror(errno));
		return -1;
	}
	if (fsync(pfd) < 0) {
		LOGE("清空后 fsync 失败: %s", strerror(errno));
		return -1;
	}
	if(lseek(pfd, 0, SEEK_SET) == (off_t)-1){
		LOGE("flush_pending 复位失败: %s", strerror(errno));
		return -1;
	}


	clock_gettime(CLOCK_MONOTONIC, &t1);
	double ms = (t1.tv_sec - t0.tv_sec) * 1000.0
              + (t1.tv_nsec - t0.tv_nsec) / 1e6;
	LOGI("补发完成: %zu 字节, 耗时 %.2f ms", total, ms);
	
	return 0;
}
