#ifndef TAP_SERVER_H
# define TAP_SERVER_H

# include <stdbool.h>
# include <stdint.h>
# include <sys/types.h>
# include "tap_world.h"

# define BUFFER_SIZE 1024
# define PORT 4242
# define MAX_CLIENTS 1023
# define PLAYER_MAX_HP 100
# define PLAYER_BASE_DMG 15

typedef struct s_player
{
	int				fd;
	char			buffer[BUFFER_SIZE];
	int				total_bytes;
	int				hp;
	int				max_hp;
	int				damage;
	t_room			*current_room;
	t_item			*inventory;
	t_quest			*active_quest;
	int				quest_progress;
	bool			quest_done;
	struct s_player	**players;
}	t_player;

char	*read_file_to_string(const char *filepath);

/* net_server.c */
int		init_server_socket(uint16_t port);
int		run_server_loop(int server_fd, t_world *world);
int		ft_send_all(int sender_fd, char *buffer, int nbytes);

/* client_session.c */
int		accept_client(int new_fd, t_world *world, t_player **list_players);
void	destroy_client_session(int fd, t_player **list_players);
int		process_client_input(t_player *player, const char *data,
			ssize_t nbytes, t_world *world);
int		send_to_player(int fd, const char *msg);
void	broadcast_room(t_room *room, t_player **players,
			int exclude_fd, const char *msg);

/* game_commands.c */
int		dispatch_command(t_player *player, t_world *world, char *cmd);
int		cmd_look(t_player *player, t_world *world, const char *arg);

/* game_actions.c */
int		cmd_take(t_player *player, t_world *world, const char *arg);
int		cmd_drop(t_player *player, t_world *world, const char *arg);
int		cmd_inventory(t_player *player, t_world *world, const char *arg);
int		cmd_talk(t_player *player, t_world *world, const char *arg);
int		cmd_attack(t_player *player, t_world *world, const char *arg);
int		cmd_quest(t_player *player, t_world *world, const char *arg);

#endif