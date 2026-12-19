#ifndef CONFIG_H
#define CONFIG_H

struct config{
	char source_path[256];
	char pending_path[256];
	int fsync_every_n;
	char server_host[64];
	int server_port;
	int reconnect_interval_sec;
	int poll_interval_ms;
	int max_line_len;
	int log_level;
};

int config_load(const char*path, struct config *cfg);

#endif
