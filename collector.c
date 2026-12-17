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

#define BUFSIZE 128
#define LINEMAX 512

//S8-1 begin
struct config{
	char source_path[256];
	char pending_path[256];
	int fsync_every_n;
	char server_host[64];
	int server_port;
	int reconnect_interval_sec;
	int poll_interval_ms;
	int max_line_len;
};
static char *trim(char* s);

static int parse_int(const char *s, int min, int max, int *result);
static int copy_str(char *dst, size_t dstlen, const char *src);

static void config_set_default(struct config *cfg);
static int config_load(const char*path, struct config *cfg);


//S8-1 end

static int try_connect(const struct sockaddr_in *addr);
static int flush_pending(int sockfd, int pfd);

char line[LINEMAX];
size_t line_len = 0;
int connected = 0;
time_t last_try = 0;
int pending_line_count = 0;

int main(){
//S8-3 begin
	struct config cfg;
	if(config_load("./collector.conf", &cfg) < 0){ fprintf(stderr,"config err, exit!\n"); exit(1);}


	if(cfg.max_line_len > LINEMAX){fprintf(stderr, "max_line_len 超过编译上限 %d\n", LINEMAX); exit(1);}
//S8-3 end

	signal(SIGPIPE, SIG_IGN);
	int fd, pendingfd;
	ssize_t ret;
	int discarding = 0;
	char buf[BUFSIZE];
	int socketfd = -1;

	fd = open(cfg.source_path,O_RDONLY); //cfg1.
	if(fd < 0){
		perror("open ./data.txt err");
		exit(1);
	}
	pendingfd = open(cfg.pending_path, O_RDWR | O_CREAT | O_APPEND, 0664); //cfg2.
	if(pendingfd < 0){
		perror("open ./pending.log err");
		close(fd);
		exit(1);
}
	lseek(fd,0,SEEK_END);
	struct sockaddr_in recvaddr;
	memset(&recvaddr, 0, sizeof(recvaddr));

	recvaddr.sin_family = AF_INET;
	recvaddr.sin_port = htons(cfg.server_port); //cfg3.
	inet_pton(AF_INET,cfg.server_host, &recvaddr.sin_addr); //cfg4.

	while((socketfd = try_connect(&recvaddr)) < 0){
		fprintf(stderr,"Connecting...1s\n");
		sleep(1);
	}
	connected = 1;

	if(flush_pending(socketfd, pendingfd) < 0){
		connected = 0;
		close(socketfd);
		socketfd = -1;
		fprintf(stderr,"pendingsend err");
	}

	while(1){
		if(!connected){
			time_t now_time = time(NULL);
			if((now_time - last_try) >= cfg.reconnect_interval_sec){ //cfg5.
				last_try = now_time;
				if((socketfd = try_connect(&recvaddr)) < 0){
					fprintf(stderr,"Try Reconnecting...1s\n");
				}else{
					connected = 1;
					fprintf(stderr,"Try Reconnected!\n");
					if(flush_pending(socketfd, pendingfd) < 0){
						connected = 0;
						close(socketfd);
						socketfd = -1;
						fprintf(stderr,"pendingsend err");
					}
				}
			}	
		}
		ret = read(fd,buf,sizeof(buf));
		if(ret < 0){
			perror("read ./data.txt err");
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
								write(pendingfd, out+send_len, out_len-send_len); //try1 ___ No Check!
								break;
							}else if(n == 0){ break; }
							send_len+=n;
						}

					}else{
						while(write_len < out_len){
							ssize_t m = write(pendingfd, out + write_len, out_len-write_len);
							if(m < 0){
								perror("write to pending.log err");
								break;
							}else if(m == 0){ break; }
							write_len += m;
						}
						if(++pending_line_count >= cfg.fsync_every_n){ //cfg.7
							if(fsync(pendingfd) < 0){ perror("fsync");}
							pending_line_count = 0;
						}
					}
				}
				discarding = 0;
				line_len = 0;
				continue;
			}

			if(discarding == 1) continue;

			if(line_len < (size_t)cfg.max_line_len - 1){ //cfg.8
				line[line_len] = buf[i];
				line_len++; 
			}else{ //
				fprintf(stderr,"警告: 单行超过 %zu 字节,已丢弃\n",cfg.max_line_len-1);
				discarding =1;
				line_len = 0;
			}		
		}
	}

	return 0;
}

static int try_connect(const struct sockaddr_in *addr){
	int socketfd;
	socketfd = socket(AF_INET,SOCK_STREAM, 0);
	if(socketfd < 0){ //NOTE.应对socket失败的情况，重试
		return -1;
	}

	if(connect(socketfd, (struct sockaddr*)addr, sizeof((*addr))) < 0){
		close(socketfd);
		return -1;
	}else{
		return socketfd;	
	}
}

static int flush_pending(int sockfd, int pfd){
	if(lseek(pfd, 0, SEEK_SET) == (off_t)-1){perror("flush_pending lseek err"); return -1;}

	while(1){
		char tmp[1024];
		ssize_t n = read(pfd, tmp, sizeof(tmp));
		if(n < 0){ perror("read ./pending.log err"); return -1;
		}else if(n == 0){ break; }

		int off = 0;
		while(off < n){
			ssize_t m = send(sockfd, tmp+off, n-off, 0);
			if(m <= 0){ perror("send pending.log to server err"); return -1; }
			off += m;
		}
	}	
	if(ftruncate(pfd, 0) < 0){ perror("flush_pending ftruncate err"); return -1;}
	if (fsync(pfd) < 0) { perror("fsync"); return -1; }
	if(lseek(pfd, 0, SEEK_SET) == (off_t)-1){perror("flush_pending lseek err"); return -1;}
	
	return 0;
}
//S8-2 begin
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
}

static int parse_int(const char *s, int min, int max, int *result){
	if(s == NULL || result == NULL) return -1;

	char *end = NULL;
	long v = strtol(s, &end, 10);
	if( end == s || *end != '\0'){ fprintf(stderr, "strtol result illegal!\n"); return -1;}

	if( v<min || v>max){ fprintf(stderr, "strtol result over range[%d,%d]\n", min,max); return -1;}

	*result = (int)v;
	return 0;
}
static int copy_str(char *dst, size_t dstlen, const char *src){
	if(src == NULL || dst == NULL) return -1;
	if (*src == '\0') {
    		fprintf(stderr, "值不能为空\n");
    		return -1;
	}

	if(strlen(src)+1 > dstlen){ fprintf(stderr,"fnprintf err\n"); return -1;}

	snprintf(dst, dstlen, "%s", src);
	return 0;
}

static int config_load(const char* path, struct config *cfg){

	if(cfg == NULL) return -1;
	config_set_default(cfg);

	FILE * fp = fopen(path, "r");
	if(fp == NULL){ perror("config_load fopen err"); return -1; }

	char line[256];
	int lineno = 0;

	while(fgets(line,sizeof(line), fp)){
		++lineno;
		char *s = trim(line);
		s[strcspn(s, "\r\n")] = '\0';

		if(*s == '\0' || *s == '#') continue;

		char *eq = strchr(s, '=');
		if(eq == NULL){ fprintf(stderr,"cannot find =\n"); fclose(fp); return -1; }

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
		}else{
			fprintf(stderr, "第 %d 行: 未知配置项 %s，忽略\n", lineno, key);
		}
		if(ret < 0){
			fclose(fp);
			return -1;
		}
	}
	fclose(fp);
	return 0;
}


