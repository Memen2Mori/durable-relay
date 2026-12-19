#define _GNU_SOURCE //
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include <netinet/in.h> //
#include <string.h>
#define BUFSIZE 128

int main(){
	int sockfd = socket(AF_INET, SOCK_STREAM, 0);
	if(sockfd < 0){perror("socket err");exit(1);}
// 
	int on = 1;
	setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)); //NOTE1.端口复用设置
//
	struct sockaddr_in recvaddr;
	memset(&recvaddr, 0, sizeof(recvaddr)); //NOTE2.sockaddr_in类型的结构体必须先清0，避免脏数据；
	recvaddr.sin_family = AF_INET;
	recvaddr.sin_port = htons(8080); //NOTE3.端口转换输入int，转为网络字节序
	recvaddr.sin_addr.s_addr = htonl(INADDR_ANY); //NOTE4.sin_addr是结构体，其中成员s_addr为地址，INADDR_ANY即0.0.0.0
	socklen_t recvaddr_len = sizeof(recvaddr);
	if(bind(sockfd,(struct sockaddr*)&recvaddr, recvaddr_len) < 0){perror("bind arr"); exit(1);}

	if(listen(sockfd, 5) < 0){perror("listen err");exit(1);}
	
	int listenfd = accept(sockfd, NULL, NULL);
	if(listenfd < 0){perror("accept err");exit(1);}

	char buf[BUFSIZE];

	while(1){
		ssize_t n = recv(listenfd, buf, sizeof(buf)-1, 0);// size-1
		if(n > 0){ //接收到字节，直接输出
			buf[n] = '\0';
			fprintf(stdout, "%s",buf);//NOTE5.TCP 是字节流，没有消息边界：分隔符必须跟着数据走（发送端补 \n），接收端只按边界重组，绝不能自己加（因为recv的切分是任意的）。
//			fputs(buf,stdout);
		}else if(n == 0){ //未接收到字节，说明断开连接
			printf("\ndisconnected\n");
			break;
		}else{
			perror("recv err");
			break;
		}
	}

	close(listenfd);
	close(sockfd);
	return 0;
}

