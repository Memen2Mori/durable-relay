#include "config.h"

#include <stdio.h>      /* fopen, fgets, snprintf, fprintf */
#include <stdlib.h>     /* strtol */
#include <string.h>     /* strlen, strchr, strcmp, strcspn, strcpy */
#include <errno.h>      /* errno, strerror */

#include "logger.h"

static char* trim(char* s){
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
	cfg->log_level = 1;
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

int config_load(const char* path, struct config *cfg){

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
		}else if(!strcmp(key,"log_level")){
			ret = parse_int(val, 0, 3 , &cfg->log_level);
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
