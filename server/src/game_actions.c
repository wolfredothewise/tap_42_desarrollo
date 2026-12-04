#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "cJSON.h"
#include "tap_server.h"
#include "tap_world.h"

static t_item	*detach_item(t_item **head, const char *query)
{
	t_item	*prev;
	t_item	*curr;

	prev = NULL;
	curr = *head;
	while (curr)
	{
		if (strcasecmp(curr->id, query) == 0
			|| strcasecmp(curr->name, query) == 0)
		{
			if (prev)
				prev->next = curr->next;
			else
				*head = curr->next;
			curr->next = NULL;
			return (curr);
		}
		prev = curr;
		curr = curr->next;
	}
	return (NULL);
}

static t_npc	*find_room_npc(t_npc *head, const char *query)
{
	while (head)
	{
		if (strcasecmp(head->id, query) == 0
			|| strcasecmp(head->name, query) == 0)
			return (head);
		head = head->next;
	}
	return (NULL);
}

int	cmd_take(t_player *player, t_world *world, const char *arg)
{
	t_item	*item;
	char	resp[256];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "ERR 404 ITEM_NOT_FOUND\n"));
	item = detach_item(&player->current_room->items, arg);
	if (!item)
		return (send_to_player(player->fd, "ERR 404 ITEM_NOT_FOUND\n"));
	if (!item->obtainable)
	{
		item_add_back(&player->current_room->items, item);
		return (send_to_player(player->fd, "ERR 404 ITEM_NOT_FOUND\n"));
	}
	item_add_back(&player->inventory, item);
	log_event("INFO", "WORLD_ITEM_TAKE", player->ip, player->username, item->id);
	if (player->active_quest && !player->quest_done
		&& strcmp(player->active_quest->type, "fetch") == 0
		&& strcasecmp(player->active_quest->target_id, item->id) == 0)
		player->quest_progress++;
	snprintf(resp, sizeof(resp), "OK taken=%s\n", item->id);
	return (send_to_player(player->fd, resp));
}

int	cmd_drop(t_player *player, t_world *world, const char *arg)
{
	t_item	*item;
	char	resp[256];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "ERR 404 ITEM_NOT_IN_INVENTORY\n"));
	item = detach_item(&player->inventory, arg);
	if (!item)
		return (send_to_player(player->fd, "ERR 404 ITEM_NOT_IN_INVENTORY\n"));
	item_add_back(&player->current_room->items, item);
	log_event("INFO", "WORLD_ITEM_DROP", player->ip, player->username, item->id);
	snprintf(resp, sizeof(resp), "OK dropped=%s\n", item->id);
	return (send_to_player(player->fd, resp));
}

int	cmd_inventory(t_player *player, t_world *world, const char *arg)
{
	cJSON	*arr;
	t_item	*it;
	char	*json_str;
	char	resp[BUFFER_SIZE * 2];

	(void)world;
	(void)arg;
	arr = cJSON_CreateArray();
	if (!arr)
		return (-1);
	for (it = player->inventory; it; it = it->next)
		cJSON_AddItemToArray(arr, cJSON_CreateString(it->id));
	json_str = cJSON_PrintUnformatted(arr);
	cJSON_Delete(arr);
	if (!json_str)
		return (-1);
	snprintf(resp, sizeof(resp), "OK %s\n", json_str);
	free(json_str);
	return (send_to_player(player->fd, resp));
}

int	cmd_talk(t_player *player, t_world *world, const char *arg)
{
	t_npc	*npc;
	char	resp[BUFFER_SIZE];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "ERR 404 NPC_NOT_FOUND\n"));
	npc = find_room_npc(player->current_room->npcs, arg);
	if (!npc)
		return (send_to_player(player->fd, "ERR 404 NPC_NOT_FOUND\n"));
	log_event("INFO", "WORLD_NPC_TALK", player->ip, player->username, npc->id);
	snprintf(resp, sizeof(resp), "OK %s\n",
		npc->dialogue ? npc->dialogue : "...");
	return (send_to_player(player->fd, resp));
}

static int	send_combat_json(t_player *player, int target_hp,
		int dmg, const char *status)
{
	cJSON	*root;
	char	*json_str;
	char	resp[512];

	root = cJSON_CreateObject();
	if (!root)
		return (-1);
	cJSON_AddNumberToObject(root, "attacker_hp", player->hp);
	cJSON_AddNumberToObject(root, "target_hp", target_hp);
	cJSON_AddNumberToObject(root, "damage", dmg);
	cJSON_AddStringToObject(root, "status", status);
	json_str = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	if (!json_str)
		return (-1);
	snprintf(resp, sizeof(resp), "OK %s\n", json_str);
	free(json_str);
	return (send_to_player(player->fd, resp));
}

int	cmd_attack(t_player *player, t_world *world, const char *arg)
{
	t_npc	*npc;
	int		dmg;
	char	evt[128];

	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "ERR 404 NPC_NOT_FOUND\n"));
	npc = find_room_npc(player->current_room->npcs, arg);
	if (!npc)
		return (send_to_player(player->fd, "ERR 404 NPC_NOT_FOUND\n"));
	if (strcmp(npc->role, "enemy") != 0 || npc->hp <= 0)
		return (send_to_player(player->fd, "ERR 405 NPC_NOT_HOSTILE\n"));
	dmg = player->damage + (player->inventory ? 10 : 0);
	npc->hp -= dmg;
	if (npc->hp <= 0)
	{
		npc->hp = 0;
		log_event("INFO", "WORLD_COMBAT_WIN", player->ip,
			player->username, npc->id);
		if (player->active_quest && !player->quest_done
			&& strcmp(player->active_quest->type, "kill") == 0
			&& strcasecmp(player->active_quest->target_id, npc->id) == 0)
			player->quest_progress++;
		return (send_combat_json(player, 0, dmg, "defeated"));
	}
	player->hp -= npc->damage;
	if (player->hp <= 0)
	{
		snprintf(evt, sizeof(evt), "EVT ROOM PRESENCE LEAVE %s\n",
			player->username);
		broadcast_room(player->current_room, player->players, player->fd, evt);
		player->hp = player->max_hp / 2;
		player->current_room = world->spawn_room;
		log_event("WARN", "WORLD_PLAYER_RESPAWN", player->ip,
			player->username, npc->id);
		snprintf(evt, sizeof(evt), "EVT ROOM PRESENCE ENTER %s\n",
			player->username);
		broadcast_room(player->current_room, player->players, player->fd, evt);
		return (send_combat_json(player, npc->hp, dmg, "respawned"));
	}
	return (send_combat_json(player, npc->hp, dmg, "combat"));
}

int	cmd_quest(t_player *player, t_world *world, const char *arg)
{
	t_npc	*npc;
	t_quest	*q;
	t_item	*reward;
	cJSON	*root;
	char	*json_str;
	char	resp[BUFFER_SIZE];

	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "ERR 404 NPC_NOT_FOUND\n"));
	npc = find_room_npc(player->current_room->npcs, arg);
	if (!npc)
		return (send_to_player(player->fd, "ERR 404 NPC_NOT_FOUND\n"));
	if (!npc->quest_id)
		return (send_to_player(player->fd, "ERR 406 NO_QUEST_AVAILABLE\n"));
	q = find_quest_by_id(world->quests, npc->quest_id);
	if (!q || (player->active_quest == q && player->quest_done))
		return (send_to_player(player->fd, "ERR 406 NO_QUEST_AVAILABLE\n"));
	root = cJSON_CreateObject();
	if (!root)
		return (-1);
	if (player->active_quest == q && player->quest_progress >= q->count)
	{
		player->quest_done = true;
		reward = find_item_by_id(world->item_catalog, q->reward_item_id);
		if (reward)
			item_add_back(&player->inventory, clone_item(reward));
		log_event("INFO", "QUEST_COMPLETED", player->ip,
			player->username, q->id);
		cJSON_AddStringToObject(root, "quest_id", q->id);
		cJSON_AddStringToObject(root, "reward", q->reward_item_id);
		cJSON_AddStringToObject(root, "status", "completed");
	}
	else
	{
		player->active_quest = q;
		player->quest_progress = 0;
		player->quest_done = false;
		log_event("INFO", "QUEST_ACCEPTED", player->ip,
			player->username, q->id);
		cJSON_AddStringToObject(root, "quest_id", q->id);
		cJSON_AddStringToObject(root, "description", q->description);
		cJSON_AddStringToObject(root, "reward", q->reward_item_id);
		cJSON_AddStringToObject(root, "status", "available");
	}
	json_str = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	if (!json_str)
		return (-1);
	snprintf(resp, sizeof(resp), "OK %s\n", json_str);
	free(json_str);
	return (send_to_player(player->fd, resp));
}

int	cmd_quests(t_player *player, t_world *world, const char *arg)
{
	cJSON	*arr;
	cJSON	*item;
	char	prog[32];
	char	*json_str;
	char	resp[BUFFER_SIZE];

	(void)world;
	(void)arg;
	arr = cJSON_CreateArray();
	if (!arr)
		return (-1);
	if (player->active_quest)
	{
		item = cJSON_CreateObject();
		if (!item)
		{
			cJSON_Delete(arr);
			return (-1);
		}
		snprintf(prog, sizeof(prog), "%d/%d",
			player->quest_progress, player->active_quest->count);
		cJSON_AddStringToObject(item, "quest_id", player->active_quest->id);
		cJSON_AddStringToObject(item, "status",
			player->quest_done ? "completed" : "active");
		cJSON_AddStringToObject(item, "progress", prog);
		cJSON_AddItemToArray(arr, item);
	}
	json_str = cJSON_PrintUnformatted(arr);
	cJSON_Delete(arr);
	if (!json_str)
		return (-1);
	snprintf(resp, sizeof(resp), "OK %s\n", json_str);
	free(json_str);
	return (send_to_player(player->fd, resp));
}