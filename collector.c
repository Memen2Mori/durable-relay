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

#define BUFSIZE 128
#define LINEMAX 64

static int connect_to_server(const struct sockaddr_in *addr);

char line[LINEMAX]; //
size_t line_len = 0; //

int main(){
	signal(SIGPIPE, SIG_IGN);
	int fd;
	ssize_t ret;
	int discarding = 0;
	char buf[BUFSIZE];
	fd = open("./data.txt",O_RDONLY);
	if(fd < 0){
		perror("open ./data.txt err");
		exit(1);
	}
	lseek(fd,0,SEEK_END);//

//	int socketfd = socket(AF_INET, SOCK_STREAM, 0);
//	if(socketfd < 0){ perror("socket err"); exit(1);}
	struct sockaddr_in recvaddr;
	memset(&recvaddr, 0, sizeof(recvaddr));

	recvaddr.sin_family = AF_INET;
	recvaddr.sin_port = htons(8080);
//	recvaddr.sin_addr.s_addr = htonl(INADDR_ANY);
	inet_pton(AF_INET,"127.0.0.1", &recvaddr.sin_addr);//

//	if(connect(socketfd, (struct sockaddr*)&recvaddr, sizeof(recvaddr)) < 0){perror("connect err"); exit(1);}
//S5-2 begin restruct
	int socketfd = connect_to_server(&recvaddr);
//S5-2 end restruct		

	while(1){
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
//					printf("%s\n",line);
					char out[LINEMAX + 2];
					int out_len = snprintf(out, sizeof(out), "%s\n", line); //
//S5-1 begin
					ssize_t send_len =  0; //记录已发出
					while(send_len < out_len){ //NOTE.循环发，解决部分写入问题
						ssize_t n = send(socketfd, out + send_len, out_len-send_len, 0); //下次从记录处发送
						if(n < 0){ //每次已发出n个字节
							close(socketfd);
							socketfd = connect_to_server(&recvaddr);
						}
						send_len+=n; //每次记录
					}
//S5-2 end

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

//S5-3 begin restruct
static int connect_to_server(const struct sockaddr_in *addr){
	int socketfd;
	while(1){
		socketfd = socket(AF_INET,SOCK_STREAM, 0);
		if(socketfd < 0){ //NOTE.应对socket失败的情况，重试
			perror("socket err, but retry");
			sleep(1);
			continue;
		}

		if(connect(socketfd, (struct sockaddr*)addr, sizeof((*addr))) < 0){
			close(socketfd);//NOTE.应对socket成功，但connect失败，就需要关掉，回到while循环头，防止fd泄漏
			usleep(1000 * 1000);
			fprintf(stderr,"Connecting...1s\n");
		}else{
			fprintf(stderr,"Connect Success!\n");
			return socketfd;	
		}
	}
}
//S5-3 end restruct


