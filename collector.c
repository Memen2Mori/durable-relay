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
#include <stdarg.h> //S8-1 INCLUDE
#include <errno.h>

#define BUFSIZE 128
#define LINEMAX 512

struct config{
	char source_path[256];
	char pending_path[256];
	int fsync_every_n;
	char server_host[64];
	int server_port;
	int reconnect_interval_sec;
	int poll_interval_ms;
	int max_line_len;
	int log_level;
};
static char *trim(char* s);
static int parse_int(const char *s, int min, int max, int *result);
static int copy_str(char *dst, size_t dstlen, const char *src);
static void config_set_default(struct config *cfg);
static int config_load(const char*path, struct config *cfg);
static int try_connect(const struct sockaddr_in *addr);
static int flush_pending(int sockfd, int pfd);

//S8-2 begin
enum {LOG_DEBUG=0, LOG_INFO, LOG_WARN, LOG_ERR};
static int g_log_level = LOG_INFO;

static void log_set_level(int log_level){g_log_level = log_level;}
static void log_msg(int level, const char*file, int line, const char *fmt, ...){
	if(level < g_log_level){ return; }

	static const char *names[] = {"DEBUG", "INFO ", "WARN ", "ERROR"}; //NOTE. static = g, avoid repeat defining;
	const char *name = (level>=0 && level<=3) ? names[level] : "??????";
/*
	if(level>=0 && level <= 3) const char *name = names[level];
	else const char *name = "??????"

*/

	time_t t = time(NULL);
	struct tm tmv;
	localtime_r(&t, &tmv); //NOTE. time_t ->get-> Y-M-D H:M:S struct tm
	char ts[32];
	strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv); //NOTE. struct tm ->get-> char timeformat

	fprintf(stderr,"[%s] [%s] %s:%d   ", ts, name, file, line);

	va_list ap; //NOTE. para*
	va_start(ap, fmt); //NOTE. para* = fmt++
	vfprintf(stderr,fmt,ap); //NOTE. for(fmt){ get *(ap++) }; printf(stderr, fmt, all ap);
	va_end(ap); //NOTE. close para*

//	fputc('\n', stderr);
	fprintf(stderr,"\n");

}

#define LOGD(...) log_msg(LOG_DEBUG,__FILE__,__LINE__,__VA_ARGS__)
#define LOGI(...) log_msg(LOG_INFO,__FILE__,__LINE__,__VA_ARGS__)
#define LOGW(...) log_msg(LOG_WARN,__FILE__,__LINE__,__VA_ARGS__)
#define LOGE(...) log_msg(LOG_ERR,__FILE__,__LINE__,__VA_ARGS__)

int conn_logged = 1;      /* 初值：启动时是连上的 */
//S8-2 end

char line[LINEMAX];
size_t line_len = 0;
int connected = 0;
time_t last_try = 0;
int pending_line_count = 0;

int main(){
	struct config cfg;
	if(config_load("./collector.conf", &cfg) < 0){LOGE("配置加载失败，退出"); exit(1);}
	if(cfg.max_line_len > LINEMAX){LOGE("max_line_len(%d) 超过编译上限(%d)", cfg.max_line_len, LINEMAX); exit(1);}

//S8-6 begin
	log_set_level(cfg.log_level);
//S8-6 end

	signal(SIGPIPE, SIG_IGN);
	int fd, pendingfd;
	ssize_t ret;
	int discarding = 0;
	char buf[BUFSIZE];
	int socketfd = -1;

	fd = open(cfg.source_path,O_RDONLY); //cfg1.
	if(fd < 0){ LOGE("打开数据源 %s 失败: %s", cfg.source_path, strerror(errno)); exit(1); } // log1. e

	pendingfd = open(cfg.pending_path, O_RDWR | O_CREAT | O_APPEND, 0664); //cfg2.
	if(pendingfd < 0){ LOGE("打开缓存 %s 失败: %s", cfg.pending_path, strerror(errno)); close(fd); exit(1); } // log2. e

	lseek(fd,0,SEEK_END);
	struct sockaddr_in recvaddr;
	memset(&recvaddr, 0, sizeof(recvaddr));

	recvaddr.sin_family = AF_INET;
	recvaddr.sin_port = htons(cfg.server_port); //cfg3.
	inet_pton(AF_INET,cfg.server_host, &recvaddr.sin_addr); //cfg4.

	while((socketfd = try_connect(&recvaddr)) < 0){ LOGW("启动连接失败，1 秒后重试"); sleep(1); } // log3. w
	LOGI("启动连接成功");
	connected = 1;

	if(flush_pending(socketfd, pendingfd) < 0){ connected = 0; close(socketfd); socketfd = -1; LOGW("补发失败，连接断开"); conn_logged = 0;} // log4. w

	while(1){
		if(!connected){
			time_t now_time = time(NULL);
			if((now_time - last_try) >= cfg.reconnect_interval_sec){ //cfg5.
				last_try = now_time;
				if((socketfd = try_connect(&recvaddr)) < 0){
					LOGD("重连接失败，1 秒后重试"); 
				}else{
					connected = 1;
					if(!conn_logged){LOGI("重连成功"); conn_logged = 1; }// log5. i
					if(flush_pending(socketfd, pendingfd) < 0){
						connected = 0;
						close(socketfd);
						socketfd = -1;
						if(conn_logged){LOGW("补发失败，连接断开"); conn_logged = 0; } 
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
					ssize_t send_len =  0;
					ssize_t write_len = 0;
					if(connected){
						while(send_len < out_len){
							ssize_t n = send(socketfd, out + send_len, out_len-send_len, 0);
							if(n < 0){
								close(socketfd);
								socketfd = -1;
								connected = 0;
								if(conn_logged){ LOGW("连接断开，进入重连模式"); conn_logged = 0; }
								write(pendingfd, out+send_len, out_len-send_len); //try1 ___ No Check!
								break;
							}else if(n == 0){ break; }
							send_len+=n;
						}

					}else{
						while(write_len < out_len){
							ssize_t m = write(pendingfd, out + write_len, out_len-write_len);
							if(m < 0){LOGE("写缓存失败: %s", strerror(errno)); break;// log7. e
							}else if(m == 0){ break; }
							write_len += m;
						}
						if(++pending_line_count >= cfg.fsync_every_n){ //cfg.7
							if(fsync(pendingfd) < 0){LOGE("fsync 失败: %s", strerror(errno));} // log8. e
							pending_line_count = 0;
						}
					}
				}
				discarding = 0;
				line_len = 0;
				continue;
			}

			if(discarding == 1) continue;

			if(line_len < (size_t)cfg.max_line_len - 1){ line[line_len++] = buf[i]; //cfg.8
			}else{ LOGW("单行超过 %d 字节，已丢弃", cfg.max_line_len - 1); discarding =1; line_len = 0; }		
		}
	}

	return 0;
}

static int try_connect(const struct sockaddr_in *addr){
	int socketfd;
	socketfd = socket(AF_INET,SOCK_STREAM, 0);
	if(socketfd < 0){ return -1; }

	if(connect(socketfd, (struct sockaddr*)addr, sizeof((*addr))) < 0){ close(socketfd); return -1;
	}else{ return socketfd;	}
}

static int flush_pending(int sockfd, int pfd){
	if(lseek(pfd, 0, SEEK_SET) == (off_t)-1){LOGE("flush_pending lseek 失败: %s", strerror(errno)); return -1;}

	while(1){
		char tmp[1024];
		ssize_t n = read(pfd, tmp, sizeof(tmp));
		if(n < 0){ LOGE("读缓存失败: %s", strerror(errno)); return -1;
		}else if(n == 0){ break; }

		int off = 0;
		while(off < n){
			ssize_t m = send(sockfd, tmp+off, n-off, 0);
			if(m <= 0){ LOGE("补发发送失败: %s", strerror(errno)); return -1; }
			off += m;
		}
	}	
	if(ftruncate(pfd, 0) < 0){LOGE("清空缓存失败: %s", strerror(errno)); return -1;}
	if (fsync(pfd) < 0) {LOGE("清空后 fsync 失败: %s", strerror(errno)); return -1; }
	if(lseek(pfd, 0, SEEK_SET) == (off_t)-1){LOGE("flush_pending 复位失败: %s", strerror(errno)); return -1;}
	
	return 0;
}

static char* trim(char* s){
//	while(*s==' '||*s=='\t'||*s=='\r'||*s=='\n') s++;
	while(*s==' '||*s=='\t') s++;
	char *end = s + strlen(s);
	while(end > s &&(end[-1]== '\t' || end[-1]=='\r' || end[-1]== '\n' || end[-1]== ' ')) end--;
	*end = '\0';
	return s;
}
static void config_set_default(struct config *cfg){
	snprintf(cfg->source_path, sizeof(cfg->source_path), "./data.txt");
	snprintf(cfg->pending_path, sizeof(cfg->pending_path), "./pending.log");
	cfg->fsync_every_n = 10;
	snprintf(cfg->server_host, sizeof(cfg->server_host), "127.0.0.1");
	cfg->server_port = 8080;
	cfg->reconnect_interval_sec = 1;
	cfg->poll_interval_ms = 50;
	cfg->max_line_len = 256;
//S8-3 begin
	cfg->log_level = 1;
//S8-3 end
}
static int parse_int(const char *s, int min, int max, int *result){
	if(s == NULL || result == NULL) return -1;

	char *end = NULL;
	long v = strtol(s, &end, 10);
	if( end == s || *end != '\0'){LOGE("'%s' 不是合法整数", s); return -1;}

	if( v<min || v>max){LOGE("值 %ld 超出范围 [%d, %d]", v, min, max); return -1;}

	*result = (int)v;
	return 0;
}
static int copy_str(char *dst, size_t dstlen, const char *src){
	if(src == NULL || dst == NULL) return -1;
	if (*src == '\0') {
    		LOGE("值不能为空");
    		return -1;
	}

	if(strlen(src)+1 > dstlen){LOGE("值太长: %zu 字节，上限 %zu", strlen(src), dstlen - 1); return -1;}

	snprintf(dst, dstlen, "%s", src);
	return 0;
}

static int config_load(const char* path, struct config *cfg){

	if(cfg == NULL) return -1;
	config_set_default(cfg);

	FILE * fp = fopen(path, "r");
	if(fp == NULL){LOGE("打开配置文件 %s 失败: %s", path, strerror(errno)); return -1; }

	char cfgline[256];
	int lineno = 0;

	while(fgets(cfgline,sizeof(cfgline), fp)){
		++lineno;
		char *s = trim(cfgline);
		s[strcspn(s, "\r\n")] = '\0';

		if(*s == '\0' || *s == '#') continue;

		char *eq = strchr(s, '=');
		if(eq == NULL){ LOGE("第 %d 行: 缺少 '='", lineno); fclose(fp); return -1; }

		*eq = '\0';

		char *key = trim(s);
		char *val = trim(eq+1);

		int ret = 0;
		if(!strcmp(key,"source_path")){
			ret = copy_str(cfg->source_path, sizeof(cfg->source_path),val);
		}else if(!strcmp(key,"pending_path")){
			ret = copy_str(cfg->pending_path, sizeof(cfg->pending_path),val);
		}else if(!strcmp(key,"fsync_every_n")){
			ret = parse_int(val, 1 , 20 , &cfg->fsync_every_n);
		}else if(!strcmp(key,"server_host")){
			ret = copy_str(cfg->server_host, sizeof(cfg->server_host),val);
		}else if(!strcmp(key,"server_port")){
			ret = parse_int(val, 1, 65535, &cfg->server_port);
		}else if(!strcmp(key,"reconnect_interval_sec")){
			ret = parse_int(val, 1 , 20 , &cfg->reconnect_interval_sec);
		}else if(!strcmp(key,"poll_interval_ms")){
			ret = parse_int(val, 1 , 10000 ,&cfg->poll_interval_ms);
		}else if(!strcmp(key,"max_line_len")){
			ret = parse_int(val, 64 , 512 , &cfg->max_line_len);
//S8-4 begin
		}else if(!strcmp(key,"log_level")){
			ret = parse_int(val, 0, 3 , &cfg->log_level);
//S8-4 end
		}else{
			LOGW("第 %d 行: 未知配置项 '%s'，已忽略", lineno, key);
		}
		if(ret < 0){
			fclose(fp);
			return -1;
		}
	}
	fclose(fp);
	return 0;
}


