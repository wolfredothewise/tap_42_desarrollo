#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "tap_server.h"
#include "tap_world.h"

static t_player	*find_player_by_name(t_player **players, const char *name)
{
	int	i;

	if (!players || !name)
		return (NULL);
	i = 0;
	while (i < MAX_CLIENTS)
	{
		if (players[i] && players[i]->authenticated
			&& strcasecmp(players[i]->username, name) == 0)
			return (players[i]);
		i++;
	}
	return (NULL);
}

void	broadcast_group(int group_id, t_player **players,
		int exclude_fd, const char *msg)
{
	int	i;

	if (group_id <= 0 || !players || !msg)
		return ;
	i = 0;
	while (i < MAX_CLIENTS)
	{
		if (players[i] && players[i]->authenticated
			&& players[i]->fd != exclude_fd
			&& players[i]->group_id == group_id)
			send_to_player(players[i]->fd, msg);
		i++;
	}
}

void	leave_current_group(t_player *player)
{
	int		old_gid;
	bool	was_leader;
	int		i;
	char	evt[128];

	if (!player || player->group_id <= 0)
		return ;
	old_gid = player->group_id;
	was_leader = player->is_group_leader;
	player->group_id = 0;
	player->is_group_leader = false;
	snprintf(evt, sizeof(evt), "EVT GROUP LEAVE %s\n", player->username);
	broadcast_group(old_gid, player->players, player->fd, evt);
	if (!was_leader || !player->players)
		return ;
	i = 0;
	while (i < MAX_CLIENTS)
	{
		if (player->players[i] && player->players[i]->authenticated
			&& player->players[i]->group_id == old_gid)
		{
			player->players[i]->is_group_leader = true;
			break ;
		}
		i++;
	}
}

int	cmd_who(t_player *player, t_world *world, const char *arg)
{
	char	resp[64];

	(void)world;
	(void)arg;
	snprintf(resp, sizeof(resp), "OK players=%d\n",
		count_auth_players(player->players));
	return (send_to_player(player->fd, resp));
}

int	cmd_chat(t_player *player, t_world *world, const char *arg)
{
	char		scope[16];
	const char	*space;
	const char	*msg;
	size_t		slen;
	char		evt[BUFFER_SIZE + 64];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "ERR 400 INVALID_CHAT\n"));
	space = strchr(arg, ' ');
	if (!space)
		return (send_to_player(player->fd, "ERR 400 INVALID_CHAT\n"));
	slen = (size_t)(space - arg);
	if (slen == 0 || slen >= sizeof(scope))
		return (send_to_player(player->fd, "ERR 400 INVALID_CHAT\n"));
	memcpy(scope, arg, slen);
	scope[slen] = '\0';
	msg = space + 1;
	while (*msg == ' ')
		msg++;
	if (*msg == '\0')
		return (send_to_player(player->fd, "ERR 400 INVALID_CHAT\n"));
	if (strcasecmp(scope, "GLOBAL") == 0)
	{
		if (send_to_player(player->fd, "OK\n") == -1)
			return (-1);
		snprintf(evt, sizeof(evt), "EVT GLOBAL CHAT %s %s\n",
			player->username, msg);
		broadcast_all(player->players, -1, evt);
		return (0);
	}
	if (strcasecmp(scope, "ROOM") == 0)
	{
		if (send_to_player(player->fd, "OK\n") == -1)
			return (-1);
		snprintf(evt, sizeof(evt), "EVT ROOM CHAT %s %s\n",
			player->username, msg);
		broadcast_room(player->current_room, player->players, -1, evt);
		return (0);
	}
	if (strcasecmp(scope, "GROUP") == 0)
	{
		if (player->group_id <= 0)
			return (send_to_player(player->fd, "ERR 401 NOT_IN_GROUP\n"));
		if (send_to_player(player->fd, "OK\n") == -1)
			return (-1);
		snprintf(evt, sizeof(evt), "EVT GROUP CHAT %s %s\n",
			player->username, msg);
		broadcast_group(player->group_id, player->players, -1, evt);
		return (0);
	}
	return (send_to_player(player->fd, "ERR 400 INVALID_CHAT\n"));
}

static int	handle_group_invite(t_player *player, const char *target_name)
{
	t_player	*target;
	char		evt[128];

	if (player->group_id <= 0)
		return (send_to_player(player->fd, "ERR 401 NOT_IN_GROUP\n"));
	if (!target_name || target_name[0] == '\0')
		return (send_to_player(player->fd, "ERR 400 MISSING_TARGET\n"));
	target = find_player_by_name(player->players, target_name);
	if (!target)
		return (send_to_player(player->fd, "ERR 404 PLAYER_NOT_FOUND\n"));
	if (target->group_id > 0)
		return (send_to_player(player->fd, "ERR 402 ALREADY_IN_GROUP\n"));
	target->invited_group_id = player->group_id;
	snprintf(evt, sizeof(evt), "EVT GROUP INVITE %s\n", player->username);
	send_to_player(target->fd, evt);
	return (send_to_player(player->fd, "OK\n"));
}

static int	handle_group_join(t_player *player, const char *leader_name)
{
	t_player	*leader;
	char		resp[64];
	char		evt[128];

	if (player->group_id > 0)
		return (send_to_player(player->fd, "ERR 402 ALREADY_IN_GROUP\n"));
	if (!leader_name || leader_name[0] == '\0')
		return (send_to_player(player->fd, "ERR 400 MISSING_LEADER\n"));
	leader = find_player_by_name(player->players, leader_name);
	if (!leader || leader->group_id <= 0 || !leader->is_group_leader
		|| player->invited_group_id != leader->group_id)
		return (send_to_player(player->fd, "ERR 401 NOT_IN_GROUP\n"));
	player->group_id = leader->group_id;
	player->is_group_leader = false;
	player->invited_group_id = 0;
	snprintf(evt, sizeof(evt), "EVT GROUP JOIN %s\n", player->username);
	broadcast_group(player->group_id, player->players, player->fd, evt);
	snprintf(resp, sizeof(resp), "OK group=%d\n", player->group_id);
	return (send_to_player(player->fd, resp));
}

int	cmd_group(t_player *player, t_world *world, const char *arg)
{
	static int	next_group_id = 1;
	const char	*sub_arg;
	char		resp[64];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "ERR 400 INVALID_GROUP_CMD\n"));
	if (strcasecmp(arg, "CREATE") == 0)
	{
		if (player->group_id > 0)
			return (send_to_player(player->fd, "ERR 402 ALREADY_IN_GROUP\n"));
		player->group_id = next_group_id++;
		player->is_group_leader = true;
		player->invited_group_id = 0;
		snprintf(resp, sizeof(resp), "OK group=%d\n", player->group_id);
		return (send_to_player(player->fd, resp));
	}
	if (strcasecmp(arg, "LEAVE") == 0)
	{
		if (player->group_id <= 0)
			return (send_to_player(player->fd, "ERR 401 NOT_IN_GROUP\n"));
		leave_current_group(player);
		return (send_to_player(player->fd, "OK\n"));
	}
	if (strncasecmp(arg, "INVITE ", 7) == 0)
	{
		sub_arg = arg + 7;
		while (*sub_arg == ' ')
			sub_arg++;
		return (handle_group_invite(player, sub_arg));
	}
	if (strncasecmp(arg, "JOIN ", 5) == 0)
	{
		sub_arg = arg + 5;
		while (*sub_arg == ' ')
			sub_arg++;
		return (handle_group_join(player, sub_arg));
	}
	return (send_to_player(player->fd, "ERR 400 INVALID_GROUP_CMD\n"));
}