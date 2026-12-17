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

char line[LINEMAX]; //
size_t line_len = 0; //

int main(){
	signal(SIGPIPE, SIG_IGN); //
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

//S3-1 begin
	int socketfd = socket(AF_INET, SOCK_STREAM, 0);
	if(socketfd < 0){ perror("socket err"); exit(1);}

	struct sockaddr_in recvaddr;
	memset(&recvaddr, 0, sizeof(recvaddr));

	recvaddr.sin_family = AF_INET;
	recvaddr.sin_port = htons(8080);
//	recvaddr.sin_addr.s_addr = htonl(INADDR_ANY);
	inet_pton(AF_INET,"127.0.0.1", &recvaddr.sin_addr);//

	if(connect(socketfd, (struct sockaddr*)&recvaddr, sizeof(recvaddr)) < 0){perror("connect err"); exit(1);}
	
//S3-1 end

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
//S3-2 begin

					char out[LINEMAX + 2];
					int out_len = snprintf(out, sizeof(out), "%s\n", line); //
					if(send(socketfd, out, out_len, 0) < 0){ perror("send err"); exit(1);} //

//S3-2 end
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
