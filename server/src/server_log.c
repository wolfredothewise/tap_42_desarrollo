#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "tap_server.h"

#define CONN_HISTORY_SIZE 16

typedef struct s_conn_record
{
	char	ip[INET_ADDRSTRLEN];
	time_t	timestamp;
}	t_conn_record;

static void	format_timestamp(char *buf, size_t size)
{
	struct timespec	ts;
	struct tm		tm_info;
	long			ms;

	clock_gettime(CLOCK_REALTIME, &ts);
	gmtime_r(&ts.tv_sec, &tm_info);
	ms = ts.tv_nsec / 1000000L;
	snprintf(buf, size, "%04d-%02d-%02dT%02d:%02d:%02d.%03ldZ",
		tm_info.tm_year + 1900, tm_info.tm_mon + 1, tm_info.tm_mday,
		tm_info.tm_hour, tm_info.tm_min, tm_info.tm_sec, ms);
}

void	log_event(const char *level, const char *event, const char *ip,
		const char *player, const char *detail)
{
	cJSON	*root;
	char	ts[32];
	char	*json_line;
	FILE	*stream;

	root = cJSON_CreateObject();
	if (!root)
		return ;
	format_timestamp(ts, sizeof(ts));
	cJSON_AddStringToObject(root, "timestamp", ts);
	cJSON_AddStringToObject(root, "level", level ? level : "INFO");
	cJSON_AddStringToObject(root, "event", event ? event : "UNKNOWN");
	if (ip && ip[0] != '\0')
		cJSON_AddStringToObject(root, "ip", ip);
	if (player && player[0] != '\0')
		cJSON_AddStringToObject(root, "player", player);
	if (detail && detail[0] != '\0')
		cJSON_AddStringToObject(root, "detail", detail);
	json_line = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	if (!json_line)
		return ;
	stream = stdout;
	if (level && (strcmp(level, "WARN") == 0 || strcmp(level, "ERROR") == 0))
		stream = stderr;
	fprintf(stream, "%s\n", json_line);
	fflush(stream);
	free(json_line);
}

void	check_rapid_connections(const char *ip)
{
	static t_conn_record	history[CONN_HISTORY_SIZE];
	static int				cursor = 0;
	time_t					now;
	int						matches;
	int						i;

	if (!ip)
		return ;
	now = time(NULL);
	snprintf(history[cursor].ip, INET_ADDRSTRLEN, "%s", ip);
	history[cursor].timestamp = now;
	cursor = (cursor + 1) % CONN_HISTORY_SIZE;
	matches = 0;
	i = 0;
	while (i < CONN_HISTORY_SIZE)
	{
		if (history[i].timestamp != 0
			&& (now - history[i].timestamp) <= 3
			&& strcmp(history[i].ip, ip) == 0)
			matches++;
		i++;
	}
	if (matches > 5)
		log_event("WARN", "RAPID_CONNECTIONS", ip, NULL,
			"More than 5 connections within 3 seconds");
}