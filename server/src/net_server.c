#include <sys/socket.h> //Comunicación mediante sockets.
#include <netinet/in.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <poll.h>
#include <signal.h>
#include <errno.h>

#include "tap_server.h"
#include "tap_world.h"


static void handle_sigint(int sig);
static int clean_fds(struct pollfd *pfds, int fd_count, t_player **list_players);
static int add_new_client(struct pollfd **pfds, int new_fd, int *fd_count, int *fd_size);
static void remove_client(struct pollfd pfds[], int i, int *fd_count);
static int handle_error_server(char *perror_msg, int fd_to_close, char *printf_msg);
static int accept_and_add_event(int server_fd, struct pollfd **pfds, int *fd_count, int *fd_size, char *ip_out);
static int recv_and_send(struct pollfd *pfds, int *i, char *buffer,int *fd_count, int *active_fd, t_player **list_players, t_world *world);

static int capture_errors(struct pollfd *pfds, int *i, int *fd_count, int *active_fd, int server_fd, t_player **list_players);


volatile sig_atomic_t g_running = 1;

static void handle_sigint(int sig)
{
    (void)sig;
    g_running = 0;
}

static int clean_fds(struct pollfd *pfds, int fd_count, t_player **list_players)
{
    if (!pfds)
        return -1;
    for (int i = 0; i < fd_count; i++)
    {
        destroy_client_session(pfds[i].fd, list_players);
        close(pfds[i].fd);
    }
    free(pfds);
    return 0;  
}

// Add new fd to poll
static int add_new_client(struct pollfd **pfds, int new_fd, int *fd_count, int *fd_size)
{
    if (*fd_count == *fd_size)
    {
        int tmp_fd_size = *fd_size * 2;

        struct pollfd *tmp = realloc(*pfds, sizeof(**pfds) * (tmp_fd_size));
        if (!tmp)
            return -1;
        *pfds = tmp;
        *fd_size = tmp_fd_size;
    }
    (*pfds)[*fd_count].fd = new_fd;
    (*pfds)[*fd_count].events = POLLIN; // monitor incoming data
    (*pfds)[*fd_count].revents = 0;
    (*fd_count)++;
    return 0;
}

// Delete a disconnected client, moving the last element to its position
static void remove_client(struct pollfd pfds[], int i, int *fd_count)
{
    pfds[i] = pfds[*fd_count - 1];
    (*fd_count)--;
}

int ft_send_all(int sender_fd, char *buffer, int nbytes)
{
    if (nbytes < 0)
        return -1;
    ssize_t total_sent = 0;
    ssize_t sent;
    while (total_sent < nbytes)
    {
        sent = send(sender_fd, buffer + total_sent, (ssize_t)nbytes - total_sent, MSG_NOSIGNAL);

        if (sent == -1)
        {   
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (sent == 0)
            return -1;
        total_sent += sent;
    }
    return 0;
}

static int handle_error_server(char *perror_msg, int fd_to_close, char *printf_msg)
{
    perror(perror_msg);
    close(fd_to_close);
    if (printf_msg)
        fprintf(stderr, "%s", printf_msg);
    return -1;
}

static int	accept_and_add_event(int server_fd, struct pollfd **pfds,
		int *fd_count, int *fd_size, char *ip_out)
{
	struct sockaddr_in	client_addr;
	socklen_t			addr_len;
	int					new_fd;

	addr_len = sizeof(client_addr);
	new_fd = accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
	if (new_fd == -1)
	{
		log_event("ERROR", "ACCEPT_FAILED", NULL, NULL, strerror(errno));
		return (-1);
	}
	if (!inet_ntop(AF_INET, &client_addr.sin_addr, ip_out, INET_ADDRSTRLEN))
		snprintf(ip_out, INET_ADDRSTRLEN, "unknown");
	check_rapid_connections(ip_out);
	if (add_new_client(pfds, new_fd, fd_count, fd_size) == -1)
		return (handle_error_server("Client not connected", new_fd, NULL));
	return (new_fd);
}

static int recv_and_send(struct pollfd *pfds, int *i, char *buffer,int *fd_count, int *active_fd, t_player **list_players, t_world *world)
{
    int sender_fd = pfds[*i].fd;
    ssize_t nbytes = recv(sender_fd, buffer, BUFFER_SIZE - 1, 0);

    if (nbytes == -1)
    {
        if (errno == EINTR)
            return 0;

        perror("Error receiving message");
    }
    else if (nbytes > 0) //ver ESTOIOODOWOWOWO
    	{
    		if (list_players[sender_fd]
    			&& process_client_input(list_players[sender_fd], buffer,
    				nbytes, world) == 0)
    			return (0);
    	}

    // Si llegamos aquí, el cliente se ha desconectado
    // o ha ocurrido un error de recepción/envío.
    destroy_client_session(sender_fd, list_players);
    close(sender_fd);
    remove_client(pfds, *i, fd_count);

    (*active_fd)--;
    (*i)--;

    return -1;
}

static int capture_errors(struct pollfd *pfds, int *i, int *fd_count, int *active_fd, int server_fd, t_player **list_players)
{
    int fd = pfds[*i].fd;

    fprintf(stderr, "Error/FD inválido en socket %d (revents: %d)\n", fd, pfds[*i].revents);
    if (fd == server_fd)
    {
        fprintf(stderr, "Error fatal en el socket del servidor.\n");
        clean_fds(pfds, *fd_count, list_players);
        return -1;
    }
    destroy_client_session(fd, list_players);
    close(fd);
    remove_client(pfds, *i, fd_count);
    (*active_fd)--;
    (*i)--;
    return -2;
}

int init_server_socket(uint16_t port)
{
    //Crear el extremo sin dirección, AF_INET = IPv4, SOCK_STREAM = TCP
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1)
        return server_fd;
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1)
        return(handle_error_server("setsockopt", server_fd, "TIME_WAIT error \n"));
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
	server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
	server_addr.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1)
        return(handle_error_server("bind", server_fd, "Failed to bind socket to address\n"));

    if (listen(server_fd, 128) == -1)
        return(handle_error_server("listen", server_fd, "Failed to put socket in passive mode\n"));
    return server_fd;
}

int run_server_loop(int server_fd, t_world *world)
{
    // 1. Avisar al SO de que NO mate el programa con Ctrl+C
    struct sigaction sa = {0};
    sa.sa_handler = handle_sigint;
    sigaction(SIGINT, &sa, NULL);
    char buffer[BUFFER_SIZE];

    int fd_size = 5;
    int fd_count = 0;
    struct pollfd *pfds = malloc(sizeof(*pfds) * fd_size);
    if (!pfds)
    {
        close(server_fd);
        return -1;
    }

    pfds[0].fd = server_fd;//socket listen
    pfds[0].events = POLLIN;// data ready for read
    pfds[0].revents = 0;// data ready for read

    fd_count = 1;
    t_player *list_players[MAX_CLIENTS] = {0};

    //Main loop of events
    while(g_running)
    {
        int poll_count = poll(pfds, fd_count, 1000);
        if (poll_count < 0) 
        {
            if (errno == EINTR)
                // Interrumpido por una señal (ej. Ctrl+C).
                // Si tienes un flag global para salir limpiamente, puedes hacer break.
                // Si quieres reanudar el servidor tras otra señal, haces continue.
                continue;
            perror("Error crítico en poll");
            clean_fds(pfds, fd_count, list_players);
            return(-1);
        }
        int active_fd = fd_count;
        //revisar que sockets tienes eventos liustos
        for (int i = 0; i < active_fd; i++)
        {
            if(pfds[i].revents & (POLLIN | POLLHUP)) // Verificar si hay datos listos para leer o cierre de conexión 
            {
                //Caso A: new event in socket (server)-> new connection
                if (pfds[i].fd == server_fd)
				{
					char	client_ip[INET_ADDRSTRLEN];
					int		new_fd;

					new_fd = accept_and_add_event(server_fd, &pfds,
							&fd_count, &fd_size, client_ip);
					if (new_fd == -1)
						continue ;
					if (accept_client(new_fd, client_ip, world, list_players) == -1)
					{
						remove_client(pfds, fd_count - 1, &fd_count);
						close(new_fd);
						continue ;
					}
				}
                else //event in a socket (client)-> receive message or desconnection
                {
                    if (recv_and_send(pfds, &i, buffer, &fd_count, &active_fd, list_players, world) == -1)
                        continue;
                }
            }
            // 2. CAPTURA DE ERRORES (Evita el bucle infinito al 100% de CPU)
            else if (pfds[i].revents & (POLLERR | POLLNVAL))
            {
                if (capture_errors(pfds, &i, &fd_count, &active_fd, server_fd, list_players) == -1) //si no da vuelta
                    return -1;

            }
        }
    }
    return (clean_fds(pfds, fd_count, list_players)); 
}