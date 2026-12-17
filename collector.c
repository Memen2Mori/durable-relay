#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>

#define BUFSIZE 128
#define LINEMAX 64

char line[LINEMAX]; //
size_t line_len = 0; //

int main(){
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
					printf("%s\n",line);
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
