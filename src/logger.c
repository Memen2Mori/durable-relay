#include "logger.h"

//
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
//

static int g_log_level = LOG_INFO;

void log_set_level(int log_level){g_log_level = log_level;}
void log_msg(int level, const char*file, int line, const char *fmt, ...){
	if(level < g_log_level){ return; }

	static const char *names[] = {"DEBUG", "INFO ", "WARN ", "ERROR"}; 
	const char *name = (level>=0 && level<=3) ? names[level] : "??????";

	time_t t = time(NULL);
	struct tm tmv;
	localtime_r(&t, &tmv);
	char ts[32];
	strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);
	fprintf(stderr,"[%s] [%s] %s:%d   ", ts, name, file, line);

	va_list ap;
	va_start(ap, fmt);
	vfprintf(stderr,fmt,ap);
	va_end(ap);

	fputc('\n', stderr);
}
