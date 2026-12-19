#ifndef LOGGER_H
#define LOGGER_H

enum {LOG_DEBUG=0, LOG_INFO, LOG_WARN, LOG_ERR};


void log_set_level(int log_level);
void log_msg(int level, const char*file, int line, const char *fmt, ...);



#define LOGD(...) log_msg(LOG_DEBUG,__FILE__,__LINE__,__VA_ARGS__)
#define LOGI(...) log_msg(LOG_INFO,__FILE__,__LINE__,__VA_ARGS__)
#define LOGW(...) log_msg(LOG_WARN,__FILE__,__LINE__,__VA_ARGS__)
#define LOGE(...) log_msg(LOG_ERR,__FILE__,__LINE__,__VA_ARGS__)


#endif
