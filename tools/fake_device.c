#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>

#define BUFSIZE 32
//#define DELAY_100MS (100 * 1000)

int main(int argc, char **argv){
//S9-1 run_b.sh begin
	int interval_ms = 100;
	if (argc > 1) { 
		interval_ms = atoi(argv[1]);
        	if (interval_ms <= 0) interval_ms = 100;
    	}
//S9-1 run_b.sh end

	int number = 0;
	int tem = 25;
	int fd;
	ssize_t ret;
	fd = open("./data.txt",O_APPEND | O_CREAT | O_WRONLY, 0644);
	if(fd < 0){
		perror("open ./data.txt err");
		exit(1);
	}

	while(1){
		time_t current_time;
		current_time = time(NULL);
		if(current_time < 0){
			perror("get current time err");
			exit(1);
		}

		char buf[BUFSIZE] = {0};
		snprintf(buf,BUFSIZE,"%d,%d,%ld\n",++number,tem,current_time);
		int bufsize = strlen(buf);
		ret = write(fd,buf,bufsize);
		if(ret < 0){
			perror("write .data.txt err");
			exit(1);
		}
		usleep(interval_ms * 1000);
	}
	return 0;
}
