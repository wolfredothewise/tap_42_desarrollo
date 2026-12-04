#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tap_server.h"
#include "tap_world.h"

int	send_to_player(int fd, const char *msg)
{
	if (fd < 0 || !msg)
		return (-1);
	return (ft_send_all(fd, (char *)msg, (int)strlen(msg)));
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
		if (players[i] && players[i]->fd != exclude_fd
			&& players[i]->current_room == room)
			send_to_player(players[i]->fd, msg);
		i++;
	}
}

int	process_client_input(t_player *player, const char *data,
		ssize_t nbytes, t_world *world)
{
	size_t	free_space;
	char	*newline;
	size_t	line_len;
	size_t	consumed;
	size_t	remaining;

	if (!player || !data || !world || nbytes <= 0)
		return (-1);
	free_space = (BUFFER_SIZE - 1) - player->total_bytes;
	if ((size_t)nbytes > free_space)
		return (-1);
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
	snprintf(msg, sizeof(msg), "* Player #%d disconnected.\n", fd);
	broadcast_room(player->current_room, list_players, fd, msg);
	free_items(player->inventory);
	free(player);
	list_players[fd] = NULL;
}

int	accept_client(int new_fd, t_world *world, t_player **list_players)
{
	t_player	*player;
	char		msg[256];

	if (!world || !list_players || new_fd < 0 || new_fd >= MAX_CLIENTS)
		return (-1);
	player = calloc(1, sizeof(t_player));
	if (!player)
		return (-1);
	player->fd = new_fd;
	player->hp = PLAYER_MAX_HP;
	player->max_hp = PLAYER_MAX_HP;
	player->damage = PLAYER_BASE_DMG;
	player->current_room = world->spawn_room;
	player->players = list_players;
	list_players[new_fd] = player;
	snprintf(msg, sizeof(msg),
		"Welcome to The Answer Protocol! You are Player #%d\n", new_fd);
	if (send_to_player(new_fd, msg) == -1
		|| cmd_look(player, world, "") == -1)
	{
		destroy_client_session(new_fd, list_players);
		return (-1);
	}
	snprintf(msg, sizeof(msg), "* Player #%d entered the room.\n", new_fd);
	broadcast_room(player->current_room, list_players, new_fd, msg);
	return (0);
}