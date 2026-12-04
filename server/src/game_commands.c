#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "cJSON.h"
#include "tap_server.h"
#include "tap_world.h"

typedef struct s_cmd_entry
{
	const char	*name;
	int			(*handler)(t_player *player, t_world *world, const char *arg);
}	t_cmd_entry;

static bool	is_valid_username(const char *name)
{
	size_t	len;
	size_t	i;

	if (!name)
		return (false);
	len = strlen(name);
	if (len == 0 || len >= MAX_NAME_LEN)
		return (false);
	i = 0;
	while (i < len)
	{
		if (isspace((unsigned char)name[i]) || iscntrl((unsigned char)name[i]))
			return (false);
		i++;
	}
	return (true);
}

static int	cmd_connect(t_player *player, t_world *world, const char *arg)
{
	int		i;
	char	evt[128];

	(void)world;
	if (player->authenticated)
		return (send_to_player(player->fd, "ERR 400 ALREADY_CONNECTED\n"));
	if (!is_valid_username(arg))
		return (send_to_player(player->fd, "ERR 400 INVALID_USERNAME\n"));
	i = 0;
	while (player->players && i < MAX_CLIENTS)
	{
		if (player->players[i] && player->players[i]->authenticated
			&& strcasecmp(player->players[i]->username, arg) == 0)
			return (send_to_player(player->fd, "ERR 201 NAME_IN_USE\n"));
		i++;
	}
	snprintf(player->username, sizeof(player->username), "%s", arg);
	player->authenticated = true;
	log_event("INFO", "PLAYER_AUTH", player->ip, player->username,
		"Player authenticated");
	if (send_to_player(player->fd, "OK connected\n") == -1)
		return (-1);
	snprintf(evt, sizeof(evt), "EVT ROOM PRESENCE ENTER %s\n", player->username);
	broadcast_room(player->current_room, player->players, player->fd, evt);
	snprintf(evt, sizeof(evt), "EVT STATS players=%d\n",
		count_auth_players(player->players));
	broadcast_all(player->players, -1, evt);
	return (0);
}

static cJSON	*build_room_json(t_player *player)
{
	cJSON	*root;
	cJSON	*room_obj;
	cJSON	*exits_obj;
	cJSON	*arr;
	t_exit	*ex;
	t_item	*it;
	t_npc	*npc;
	int		i;

	root = cJSON_CreateObject();
	room_obj = cJSON_CreateObject();
	exits_obj = cJSON_CreateObject();
	if (!root || !room_obj || !exits_obj)
	{
		cJSON_Delete(root);
		cJSON_Delete(room_obj);
		cJSON_Delete(exits_obj);
		return (NULL);
	}
	cJSON_AddStringToObject(room_obj, "id", player->current_room->id);
	cJSON_AddStringToObject(room_obj, "name", player->current_room->name);
	cJSON_AddStringToObject(room_obj, "description",
		player->current_room->description ? player->current_room->description : "");
	for (ex = player->current_room->exits; ex; ex = ex->next)
		cJSON_AddStringToObject(exits_obj, ex->direction, ex->target_room_id);
	cJSON_AddItemToObject(room_obj, "exits", exits_obj);
	cJSON_AddItemToObject(root, "room", room_obj);
	arr = cJSON_CreateArray();
	for (i = 0; player->players && i < MAX_CLIENTS; i++)
	{
		if (player->players[i] && player->players[i]->authenticated
			&& player->players[i]->current_room == player->current_room)
			cJSON_AddItemToArray(arr,
				cJSON_CreateString(player->players[i]->username));
	}
	cJSON_AddItemToObject(root, "players", arr);
	arr = cJSON_CreateArray();
	for (it = player->current_room->items; it; it = it->next)
		cJSON_AddItemToArray(arr, cJSON_CreateString(it->id));
	cJSON_AddItemToObject(root, "items", arr);
	arr = cJSON_CreateArray();
	for (npc = player->current_room->npcs; npc; npc = npc->next)
		cJSON_AddItemToArray(arr, cJSON_CreateString(npc->id));
	cJSON_AddItemToObject(root, "npcs", arr);
	return (root);
}

int	cmd_look(t_player *player, t_world *world, const char *arg)
{
	cJSON	*root;
	char	*json_str;
	char	resp[BUFFER_SIZE * 4];

	(void)world;
	(void)arg;
	if (!player->current_room)
		return (-1);
	root = build_room_json(player);
	if (!root)
		return (-1);
	json_str = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	if (!json_str)
		return (-1);
	snprintf(resp, sizeof(resp), "OK %s\n", json_str);
	free(json_str);
	return (send_to_player(player->fd, resp));
}

static int	cmd_move(t_player *player, t_world *world, const char *arg)
{
	t_exit	*ex;
	char	msg[256];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "ERR 301 NO_EXIT\n"));
	ex = player->current_room->exits;
	while (ex)
	{
		if (strcasecmp(ex->direction, arg) == 0 && ex->target_room)
		{
			snprintf(msg, sizeof(msg), "EVT ROOM PRESENCE LEAVE %s\n",
				player->username);
			broadcast_room(player->current_room, player->players,
				player->fd, msg);
			player->current_room = ex->target_room;
			log_event("INFO", "WORLD_MOVE", player->ip, player->username,
				player->current_room->id);
			snprintf(msg, sizeof(msg), "OK room=%s\n",
				player->current_room->id);
			if (send_to_player(player->fd, msg) == -1)
				return (-1);
			snprintf(msg, sizeof(msg), "EVT ROOM PRESENCE ENTER %s\n",
				player->username);
			broadcast_room(player->current_room, player->players,
				player->fd, msg);
			return (0);
		}
		ex = ex->next;
	}
	return (send_to_player(player->fd, "ERR 301 NO_EXIT\n"));
}

static int	cmd_status(t_player *player, t_world *world, const char *arg)
{
	cJSON		*root;
	char		*json_str;
	char		resp[256];
	const char	*state;

	(void)world;
	(void)arg;
	state = (player->hp > player->max_hp / 2) ? "healthy" : "wounded";
	root = cJSON_CreateObject();
	if (!root)
		return (-1);
	cJSON_AddNumberToObject(root, "hp", player->hp);
	cJSON_AddNumberToObject(root, "max_hp", player->max_hp);
	cJSON_AddStringToObject(root, "status", state);
	json_str = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	if (!json_str)
		return (-1);
	snprintf(resp, sizeof(resp), "OK %s\n", json_str);
	free(json_str);
	return (send_to_player(player->fd, resp));
}

static int	cmd_quit(t_player *player, t_world *world, const char *arg)
{
	(void)world;
	(void)arg;
	send_to_player(player->fd, "OK bye\n");
	return (-1);
}

int	dispatch_command(t_player *player, t_world *world, char *cmd)
{
	static const t_cmd_entry	table[] = {
		{"CONNECT", cmd_connect}, {"LOOK", cmd_look}, {"MOVE", cmd_move},
		{"CHAT", cmd_chat}, {"WHO", cmd_who}, {"GROUP", cmd_group},
		{"TAKE", cmd_take}, {"DROP", cmd_drop}, {"INVENTORY", cmd_inventory},
		{"INV", cmd_inventory}, {"TALK", cmd_talk}, {"ATTACK", cmd_attack},
		{"STATUS", cmd_status}, {"QUEST", cmd_quest}, {"QUESTS", cmd_quests},
		{"QUIT", cmd_quit}, {NULL, NULL}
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
	if (!player->authenticated && strcasecmp(cmd, "CONNECT") != 0
		&& strcasecmp(cmd, "QUIT") != 0)
		return (send_to_player(player->fd, "ERR 401 NOT_AUTHENTICATED\n"));
	for (i = 0; table[i].name; i++)
	{
		if (strcasecmp(cmd, table[i].name) == 0)
			return (table[i].handler(player, world, arg));
	}
	return (send_to_player(player->fd, "ERR 400 UNKNOWN_COMMAND\n"));
}