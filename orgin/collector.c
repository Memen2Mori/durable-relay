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
#define LINEMAX 64
#define FSYNC_EVERY_N 10

static int try_connect(const struct sockaddr_in *addr);
static int flush_pending(int sockfd, int pfd);

char line[LINEMAX];
size_t line_len = 0;
int connected = 0;
time_t last_try = 0;
int pending_line_count = 0;

int main(){
	signal(SIGPIPE, SIG_IGN);
	int fd, pendingfd;
	ssize_t ret;
	int discarding = 0;
	char buf[BUFSIZE];
	int socketfd = -1;

	fd = open("./data.txt",O_RDONLY);
	if(fd < 0){
		perror("open ./data.txt err");
		exit(1);
	}
	pendingfd = open("./pending.log", O_RDWR | O_CREAT | O_APPEND, 0664);
	if(pendingfd < 0){
		perror("open ./pending.log err");
		close(fd);
		exit(1);
}
	lseek(fd,0,SEEK_END);
	struct sockaddr_in recvaddr;
	memset(&recvaddr, 0, sizeof(recvaddr));

	recvaddr.sin_family = AF_INET;
	recvaddr.sin_port = htons(8080);
	inet_pton(AF_INET,"127.0.0.1", &recvaddr.sin_addr);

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
			if((now_time - last_try) >= 1){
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
			usleep(50 * 1000);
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
//S7-1 begin
						if(++pending_line_count >= FSYNC_EVERY_N){
							if(fsync(pendingfd) < 0){ perror("fsync");}
							pending_line_count = 0;
						}
//S7-1 end

					}
				}
				discarding = 0;
				line_len = 0;
				continue;
			}

			if(discarding == 1) continue;

			if(line_len < sizeof(line)-1){ //
				line[line_len] = buf[i];
				line_len++; 
			}else{ //
				fprintf(stderr,"警告: 单行超过 %zu 字节,已丢弃\n",sizeof(line)-1);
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
//S7-2 begin
	if (fsync(pfd) < 0) { perror("fsync"); return -1; }
//S7-2 end
	if(lseek(pfd, 0, SEEK_SET) == (off_t)-1){perror("flush_pending lseek err"); return -1;}
	
	return 0;
}



