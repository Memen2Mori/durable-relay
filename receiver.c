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

// dkfy
	int on = 1;
	setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
//


	struct sockaddr_in recvaddr;
	memset(&recvaddr, 0, sizeof(recvaddr)); //
	recvaddr.sin_family = AF_INET;
	recvaddr.sin_port = htons(8080); //
	recvaddr.sin_addr.s_addr = htonl(INADDR_ANY); //
	socklen_t recvaddr_len = sizeof(recvaddr);
	if(bind(sockfd,(struct sockaddr*)&recvaddr, recvaddr_len) < 0){perror("bind arr"); exit(1);}

	if(listen(sockfd, 5) < 0){perror("listen err");exit(1);}
	
	int listenfd = accept(sockfd, NULL, NULL);
	if(listenfd < 0){perror("accept err");exit(1);}

	char buf[BUFSIZE];

	while(1){
		ssize_t n = recv(listenfd, buf, sizeof(buf)-1, 0);// size-1
		if(n > 0){
			buf[n] = '\0';
			fprintf(stdout, "%s",buf);//
//			fputs(buf,stdout);
		}else if(n == 0){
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
