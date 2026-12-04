#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "tap_server.h"
#include "tap_world.h"

int	send_to_player(int fd, const char *msg)
{
	char	clean[BUFFER_SIZE * 4];
	size_t	len;

	if (fd < 0 || !msg)
		return (-1);
	len = strlen(msg);
	if (len >= sizeof(clean))
		len = sizeof(clean) - 1;
	memcpy(clean, msg, len);
	while (len > 0 && (clean[len - 1] == '\n' || clean[len - 1] == '\r'))
		len--;
	clean[len] = '\0';
	if (strncmp(clean, "ERR ", 4) == 0)
		log_event("WARN", "SERVER_RESPONSE", NULL, NULL, clean);
	else
		log_event("INFO", "SERVER_RESPONSE", NULL, NULL, clean);
	return (ft_send_all(fd, (char *)msg, (int)strlen(msg)));
}

int	count_auth_players(t_player **players)
{
	int	i;
	int	count;

	if (!players)
		return (0);
	i = 0;
	count = 0;
	while (i < MAX_CLIENTS)
	{
		if (players[i] && players[i]->authenticated)
			count++;
		i++;
	}
	return (count);
}

void	broadcast_room(t_room *room, t_player **players,
		int exclude_fd, const char *msg)
{
	int	i;

	if (!room || !players || !msg)
		return ;
	i = 0;
	while (i < MAX_CLIENTS)
	{
		if (players[i] && players[i]->authenticated
			&& players[i]->fd != exclude_fd
			&& players[i]->current_room == room)
			send_to_player(players[i]->fd, msg);
		i++;
	}
}

void	broadcast_all(t_player **players, int exclude_fd, const char *msg)
{
	int	i;

	if (!players || !msg)
		return ;
	i = 0;
	while (i < MAX_CLIENTS)
	{
		if (players[i] && players[i]->authenticated
			&& players[i]->fd != exclude_fd)
			send_to_player(players[i]->fd, msg);
		i++;
	}
}

static bool	is_command_flooding(t_player *player)
{
	time_t	now;

	now = time(NULL);
	if (now != player->rate_window_start)
	{
		player->rate_window_start = now;
		player->rate_cmd_count = 1;
		return (false);
	}
	player->rate_cmd_count++;
	return (player->rate_cmd_count > MAX_CMDS_PER_SEC);
}

int	process_client_input(t_player *player, const char *data,
		ssize_t nbytes, t_world *world)
{
	size_t		free_space;
	char		*newline;
	size_t		line_len;
	size_t		consumed;
	size_t		remaining;
	const char	*pname;

	if (!player || !data || !world || nbytes <= 0)
		return (-1);
	free_space = (BUFFER_SIZE - 1) - player->total_bytes;
	if ((size_t)nbytes > free_space)
	{
		log_event("WARN", "BUFFER_OVERFLOW_ATTEMPT", player->ip,
			player->authenticated ? player->username : "unauthenticated",
			"Line exceeded 1024 bytes without newline");
		return (-1);
	}
	memcpy(player->buffer + player->total_bytes, data, (size_t)nbytes);
	player->total_bytes += (int)nbytes;
	player->buffer[player->total_bytes] = '\0';
	while ((newline = memchr(player->buffer, '\n',
				(size_t)player->total_bytes)) != NULL)
	{
		line_len = (size_t)(newline - player->buffer);
		consumed = line_len + 1;
		*newline = '\0';
		if (line_len > 0 && player->buffer[line_len - 1] == '\r')
			player->buffer[line_len - 1] = '\0';
		pname = player->authenticated ? player->username : "unauthenticated";
		if (is_command_flooding(player))
		{
			log_event("WARN", "COMMAND_FLOODING", player->ip,
				pname, player->buffer);
			send_to_player(player->fd, "ERR 429 RATE_LIMIT_EXCEEDED\n");
			return (-1);
		}
		log_event("INFO", "COMMAND_RECEIVED", player->ip,
			pname, player->buffer);
		if (dispatch_command(player, world, player->buffer) == -1)
			return (-1);
		remaining = (size_t)player->total_bytes - consumed;
		if (remaining > 0)
			memmove(player->buffer, player->buffer + consumed, remaining);
		player->total_bytes = (int)remaining;
		player->buffer[player->total_bytes] = '\0';
	}
	return (0);
}

void	destroy_client_session(int fd, t_player **list_players)
{
	t_player	*player;
	char		msg[128];

	if (!list_players || fd < 0 || fd >= MAX_CLIENTS || !list_players[fd])
		return ;
	player = list_players[fd];
	list_players[fd] = NULL;
	log_event("INFO", "CLIENT_DISCONNECT", player->ip,
		player->authenticated ? player->username : "unauthenticated",
		"Connection closed");
	if (player->authenticated)
	{
		leave_current_group(player);
		snprintf(msg, sizeof(msg), "EVT ROOM PRESENCE LEAVE %s\n",
			player->username);
		broadcast_room(player->current_room, list_players, fd, msg);
		snprintf(msg, sizeof(msg), "EVT STATS players=%d\n",
			count_auth_players(list_players));
		broadcast_all(list_players, fd, msg);
	}
	free_items(player->inventory);
	free(player);
}

int	accept_client(int new_fd, const char *client_ip, t_world *world,
		t_player **list_players)
{
	t_player	*player;

	if (!world || !list_players || new_fd < 0 || new_fd >= MAX_CLIENTS)
		return (-1);
	player = calloc(1, sizeof(t_player));
	if (!player)
		return (-1);
	player->fd = new_fd;
	snprintf(player->ip, INET_ADDRSTRLEN, "%s",
		client_ip ? client_ip : "unknown");
	player->authenticated = false;
	player->hp = PLAYER_MAX_HP;
	player->max_hp = PLAYER_MAX_HP;
	player->damage = PLAYER_BASE_DMG;
	player->current_room = world->spawn_room;
	player->players = list_players;
	list_players[new_fd] = player;
	log_event("INFO", "CLIENT_CONNECT", player->ip, NULL,
		"TCP connection established");
	if (send_to_player(new_fd, "OK hello proto=1\n") == -1)
	{
		destroy_client_session(new_fd, list_players);
		return (-1);
	}
	return (0);
}