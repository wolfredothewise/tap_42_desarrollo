#include <stdio.h>
#include <string.h>
#include <strings.h>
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
	char	msg[256];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "Usage: TAKE <item>\n"));
	item = detach_item(&player->current_room->items, arg);
	if (!item)
		return (send_to_player(player->fd, "Item not found here.\n"));
	if (!item->obtainable)
	{
		item_add_back(&player->current_room->items, item);
		return (send_to_player(player->fd, "You cannot take that.\n"));
	}
	item_add_back(&player->inventory, item);
	if (player->active_quest && !player->quest_done
		&& player->active_quest->target_id
		&& strcasecmp(player->active_quest->target_id, item->id) == 0)
		player->quest_progress++;
	snprintf(msg, sizeof(msg), "* Player #%d picked up %s.\n",
		player->fd, item->name);
	broadcast_room(player->current_room, player->players, player->fd, msg);
	snprintf(msg, sizeof(msg), "You took: %s\n", item->name);
	return (send_to_player(player->fd, msg));
}

int	cmd_drop(t_player *player, t_world *world, const char *arg)
{
	t_item	*item;
	char	msg[256];

	(void)world;
	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "Usage: DROP <item>\n"));
	item = detach_item(&player->inventory, arg);
	if (!item)
		return (send_to_player(player->fd, "You don't have that item.\n"));
	item_add_back(&player->current_room->items, item);
	snprintf(msg, sizeof(msg), "* Player #%d dropped %s.\n",
		player->fd, item->name);
	broadcast_room(player->current_room, player->players, player->fd, msg);
	snprintf(msg, sizeof(msg), "You dropped: %s\n", item->name);
	return (send_to_player(player->fd, msg));
}

int	cmd_inventory(t_player *player, t_world *world, const char *arg)
{
	char	resp[BUFFER_SIZE];
	t_item	*it;
	size_t	len;

	(void)world;
	(void)arg;
	len = (size_t)snprintf(resp, sizeof(resp),
			"HP: %d/%d | Inventory:", player->hp, player->max_hp);
	if (!player->inventory)
		snprintf(resp + len, sizeof(resp) - len, " (empty)\n");
	else
	{
		for (it = player->inventory; it && len < sizeof(resp) - 1; it = it->next)
			len += (size_t)snprintf(resp + len, sizeof(resp) - len,
					" [%s]", it->name);
		snprintf(resp + len, sizeof(resp) - len, "\n");
	}
	return (send_to_player(player->fd, resp));
}

int	cmd_talk(t_player *player, t_world *world, const char *arg)
{
	t_npc	*npc;
	t_quest	*q;
	t_item	*reward;
	char	resp[BUFFER_SIZE];

	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "Usage: TALK <npc>\n"));
	npc = find_room_npc(player->current_room->npcs, arg);
	if (!npc)
		return (send_to_player(player->fd, "Nobody by that name here.\n"));
	snprintf(resp, sizeof(resp), "[%s]: %s\n", npc->name,
		npc->dialogue ? npc->dialogue : "...");
	send_to_player(player->fd, resp);
	if (!npc->quest_id)
		return (0);
	q = find_quest_by_id(world->quests, npc->quest_id);
	if (!q)
		return (0);
	if (player->active_quest != q)
	{
		player->active_quest = q;
		player->quest_progress = 0;
		player->quest_done = false;
		snprintf(resp, sizeof(resp), "New Quest [%s]: %s\n",
			q->id, q->description ? q->description : "");
		return (send_to_player(player->fd, resp));
	}
	if (!player->quest_done && player->quest_progress >= q->count)
	{
		player->quest_done = true;
		reward = find_item_by_id(world->item_catalog, q->reward_item_id);
		if (reward)
			item_add_back(&player->inventory, clone_item(reward));
		snprintf(resp, sizeof(resp), "Quest completed! Reward received.\n");
		return (send_to_player(player->fd, resp));
	}
	return (0);
}

int	cmd_attack(t_player *player, t_world *world, const char *arg)
{
	t_npc	*npc;
	int		dmg;
	char	msg[BUFFER_SIZE];

	if (!arg || arg[0] == '\0')
		return (send_to_player(player->fd, "Usage: ATTACK <npc>\n"));
	npc = find_room_npc(player->current_room->npcs, arg);
	if (!npc)
		return (send_to_player(player->fd, "Target not found.\n"));
	if (npc->max_hp <= 0 || npc->hp <= 0)
		return (send_to_player(player->fd, "You cannot attack that.\n"));
	dmg = player->damage + (player->inventory ? 10 : 0);
	npc->hp -= dmg;
	if (npc->hp <= 0)
	{
		npc->hp = 0;
		if (player->active_quest && !player->quest_done
			&& player->active_quest->target_id
			&& strcasecmp(player->active_quest->target_id, npc->id) == 0)
			player->quest_progress++;
		snprintf(msg, sizeof(msg), "* Player #%d defeated %s!\n",
			player->fd, npc->name);
		broadcast_room(player->current_room, player->players, -1, msg);
		return (0);
	}
	player->hp -= npc->damage;
	snprintf(msg, sizeof(msg),
		"You hit %s for %d dmg (HP: %d/%d). %s hits back for %d (Your HP: %d/%d).\n",
		npc->name, dmg, npc->hp, npc->max_hp, npc->name,
		npc->damage, player->hp > 0 ? player->hp : 0, player->max_hp);
	send_to_player(player->fd, msg);
	if (player->hp <= 0)
	{
		player->hp = player->max_hp;
		player->current_room = world->spawn_room;
		send_to_player(player->fd, "You died and respawned at spawn!\n");
		return (cmd_look(player, world, ""));
	}
	return (0);
}

int	cmd_quest(t_player *player, t_world *world, const char *arg)
{
	char	resp[BUFFER_SIZE];

	(void)world;
	(void)arg;
	if (!player->active_quest)
		return (send_to_player(player->fd, "No active quest.\n"));
	snprintf(resp, sizeof(resp), "Quest [%s]: %s (%d/%d) %s\n",
		player->active_quest->id,
		player->active_quest->description ? player->active_quest->description : "",
		player->quest_progress, player->active_quest->count,
		player->quest_done ? "[COMPLETED]" : "[IN PROGRESS]");
	return (send_to_player(player->fd, resp));
}