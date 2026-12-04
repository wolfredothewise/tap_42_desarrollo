#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "tap_server.h"
#include "tap_world.h"

typedef struct s_cmd_entry
{
	const char	*name;
	int			(*handler)(t_player *player, t_world *world, const char *arg);
}	t_cmd_entry;

static void	append_fmt(char *buf, size_t size, size_t *len, const char *fmt, ...)
{
	va_list	args;
	int		written;

	if (!buf || !len || *len >= size)
		return ;
	va_start(args, fmt);
	written = vsnprintf(buf + *len, size - *len, fmt, args);
	va_end(args);
	if (written > 0)
		*len += (size_t)written;
}

static void	append_room_entities(char *buf, size_t size, size_t *len,
		t_player *player)
{
	t_exit	*ex;
	t_item	*it;
	t_npc	*npc;
	int		i;

	append_fmt(buf, size, len, "Exits:");
	for (ex = player->current_room->exits; ex; ex = ex->next)
		append_fmt(buf, size, len, " %s", ex->direction);
	append_fmt(buf, size, len, "\nItems:");
	for (it = player->current_room->items; it; it = it->next)
		append_fmt(buf, size, len, " %s", it->name);
	append_fmt(buf, size, len, "\nNPCs:");
	for (npc = player->current_room->npcs; npc; npc = npc->next)
		append_fmt(buf, size, len, " %s", npc->name);
	append_fmt(buf, size, len, "\nPlayers:");
	for (i = 0; player->players && i < MAX_CLIENTS; i++)
	{
		if (player->players[i] && player->players[i]->fd != player->fd
			&& player->players[i]->current_room == player->current_room)
			append_fmt(buf, size, len, " Player#%d", player->players[i]->fd);
	}
	append_fmt(buf, size, len, "\n");
}

int	cmd_look(t_player *player, t_world *world, const char *arg)
{
	char	resp[BUFFER_SIZE * 2];
	size_t	len;

	(void)world;
	(void)arg;
	if (!player->current_room)
		return (-1);
	len = 0;
	resp[0] = '\0';
	append_fmt(resp, sizeof(resp), &len, "\n=== %s (%s) ===\n%s\n",
		player->current_room->name,
		player->current_room->id,
		player->current_room->description ? player->current_room->description : "");
	append_room_entities(resp, sizeof(resp), &len, player);
	return (send_to_player(player->fd, resp));
}

static int	cmd_move(t_player *player, t_world *world, const char *arg)
{
	t_exit	*ex;
	char	msg[128];

	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "Usage: MOVE <direction>\n"));
	ex = player->current_room->exits;
	while (ex)
	{
		if (strcasecmp(ex->direction, arg) == 0 && ex->target_room)
		{
			snprintf(msg, sizeof(msg), "* Player #%d left (%s).\n",
				player->fd, ex->direction);
			broadcast_room(player->current_room, player->players,
				player->fd, msg);
			player->current_room = ex->target_room;
			snprintf(msg, sizeof(msg), "* Player #%d arrived.\n", player->fd);
			broadcast_room(player->current_room, player->players,
				player->fd, msg);
			return (cmd_look(player, world, ""));
		}
		ex = ex->next;
	}
	return (send_to_player(player->fd, "You cannot go that way.\n"));
}

static int	cmd_say(t_player *player, t_world *world, const char *arg)
{
	char	msg[BUFFER_SIZE];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "Usage: SAY <message>\n"));
	snprintf(msg, sizeof(msg), "[Player #%d]: %s\n", player->fd, arg);
	broadcast_room(player->current_room, player->players, -1, msg);
	return (0);
}

static int	cmd_help(t_player *player, t_world *world, const char *arg)
{
	(void)world;
	(void)arg;
	return (send_to_player(player->fd,
			"Commands: LOOK, MOVE <dir>, TAKE <item>, DROP <item>, "
			"INV, TALK <npc>, ATTACK <npc>, QUEST, SAY <msg>, QUIT\n"));
}

static int	cmd_quit(t_player *player, t_world *world, const char *arg)
{
	(void)world;
	(void)arg;
	send_to_player(player->fd, "Goodbye!\n");
	return (-1);
}

int	dispatch_command(t_player *player, t_world *world, char *cmd)
{
	static const t_cmd_entry	table[] = {
		{"LOOK", cmd_look}, {"MOVE", cmd_move}, {"TAKE", cmd_take},
		{"DROP", cmd_drop}, {"INV", cmd_inventory}, {"INVENTORY", cmd_inventory},
		{"TALK", cmd_talk}, {"ATTACK", cmd_attack}, {"QUEST", cmd_quest},
		{"SAY", cmd_say}, {"HELP", cmd_help}, {"QUIT", cmd_quit},
		{NULL, NULL}
	};
	char						*space;
	const char					*arg;
	int							i;

	if (!player || !world || !cmd)
		return (-1);
	if (cmd[0] == '\0')
		return (0);
	arg = "";
	space = strchr(cmd, ' ');
	if (space)
	{
		*space = '\0';
		arg = space + 1;
		while (*arg == ' ')
			arg++;
	}
	for (i = 0; table[i].name; i++)
	{
		if (strcasecmp(cmd, table[i].name) == 0)
			return (table[i].handler(player, world, arg));
	}
	return (cmd_help(player, world, NULL));
}