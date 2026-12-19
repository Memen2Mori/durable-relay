#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <string.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <stdarg.h>
#include <errno.h>

#include "logger.h"
#include "net.h"
#include "pending.h"
#include "config.h"
#include "io.h"

#define BUFSIZE 128
#define LINEMAX 512



static int conn_logged = 1;
static char line[LINEMAX];
static size_t line_len = 0;
static int connected = 0;
static time_t last_try = 0;
static int pending_line_count = 0;

int main(){
	struct config cfg;
	if(config_load("./collector.conf", &cfg) < 0){
		LOGE("配置加载失败，退出");
		exit(1);
	}
	if(cfg.max_line_len > LINEMAX){
		LOGE("max_line_len(%d) 超过编译上限(%d)", cfg.max_line_len, LINEMAX);
		exit(1);
	}
	log_set_level(cfg.log_level);

	signal(SIGPIPE, SIG_IGN);
	int fd, pendingfd;
	ssize_t ret;
	int discarding = 0;
	char buf[BUFSIZE];
	int socketfd = -1;

	fd = open(cfg.source_path,O_RDONLY); //cfg1.
	if(fd < 0){
		LOGE("打开数据源 %s 失败: %s", cfg.source_path, strerror(errno));
		exit(1);
	} // log1. e

	pendingfd = open(cfg.pending_path, O_RDWR | O_CREAT | O_APPEND, 0664); //cfg2.
	if(pendingfd < 0){
		LOGE("打开缓存 %s 失败: %s", cfg.pending_path, strerror(errno));
		close(fd);
		exit(1);
	} // log2. e

	lseek(fd,0,SEEK_END);
	struct sockaddr_in recvaddr;
	memset(&recvaddr, 0, sizeof(recvaddr));

	recvaddr.sin_family = AF_INET;
	recvaddr.sin_port = htons(cfg.server_port); //cfg3.
	inet_pton(AF_INET,cfg.server_host, &recvaddr.sin_addr); //cfg4.

	while((socketfd = try_connect(&recvaddr)) < 0){
		LOGW("启动连接失败，1 秒后重试");
		sleep(1);
	} // log3. w
	LOGI("启动连接成功");
	connected = 1;

	if(flush_pending(socketfd, pendingfd) < 0){
		connected = 0;
		close(socketfd);
		socketfd = -1;
		LOGW("补发失败，连接断开");
		conn_logged = 0;
	} // log4. w

	while(1){
		if(!connected){
			time_t now_time = time(NULL);
			if((now_time - last_try) >= cfg.reconnect_interval_sec){ //cfg5.
				last_try = now_time;
				if((socketfd = try_connect(&recvaddr)) < 0){
					LOGD("重连接失败，1 秒后重试"); 
				}else{
					connected = 1;
					if(!conn_logged){
						LOGI("重连成功");
						conn_logged = 1;
					}// log5. i
					if(flush_pending(socketfd, pendingfd) < 0){
						connected = 0;
						close(socketfd);
						socketfd = -1;
						if(conn_logged){
							LOGW("补发失败，连接断开");
							conn_logged = 0;
						} 
					}
				}
			}	
		}
		ret = read(fd,buf,sizeof(buf));
		if(ret < 0){
			LOGE("读数据源失败: %s", strerror(errno)); // log6. e
			exit(1);
		}else if(ret == 0){ //
			usleep(cfg.poll_interval_ms * 1000); //cfg.6
			continue;
		}		
		for(ssize_t i=0; i<ret; i++){ //
			if(buf[i] == '\n'){
				if(discarding == 0){ //
					line[line_len] = '\0';
					char out[LINEMAX + 2];
					int out_len = snprintf(out, sizeof(out), "%s\n", line);
					if(connected){
//S11-1 begin
						size_t sent = send_all(socketfd, out, (size_t)out_len);
						if (sent < (size_t)out_len) { /* 发送失败：标记离线 */
        					close(socketfd);
        					socketfd  = -1;
        					connected = 0;
						if (conn_logged) {
	    						LOGW("连接断开，进入重连模式");
	    						conn_logged = 0;
						}

						size_t remain = (size_t)out_len - sent;
						size_t w = write_all(pendingfd, out + sent, remain);
						if (w < remain) {
							LOGE("写缓存失败: %s", strerror(errno));
							}
						}
					}else{
						size_t w = write_all(pendingfd, out, (size_t)out_len);

						if (w < (size_t)out_len) {
							LOGE("写缓存失败: %s", strerror(errno));
						}

						if (++pending_line_count >= cfg.fsync_every_n) {
						if (fsync(pendingfd) < 0)
							LOGE("fsync 失败: %s", strerror(errno));
							pending_line_count = 0;
						}
					}
//S11-1 end
				}
				discarding = 0;
				line_len = 0;
				continue;
			}

			if(discarding == 1) continue;

			if(line_len < (size_t)cfg.max_line_len - 1){
				line[line_len++] = buf[i]; //cfg.8
			}else{
				LOGW("单行超过 %d 字节，已丢弃", cfg.max_line_len - 1);
				discarding =1;
				line_len = 0;
			}		
		}
	}

	return 0;
}




