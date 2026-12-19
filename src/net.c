#include "net.h"

#include <sys/socket.h>
#include <unistd.h>

int try_connect(const struct sockaddr_in *addr){
	int socketfd;
	socketfd = socket(AF_INET,SOCK_STREAM, 0);
	if(socketfd < 0)
	{
		return -1;
	}

	if(connect(socketfd, (const struct sockaddr*)addr, sizeof(*addr)) < 0)
	{
		close(socketfd);
		return -1;
	}
	else
	{
		return socketfd;
	}
}
