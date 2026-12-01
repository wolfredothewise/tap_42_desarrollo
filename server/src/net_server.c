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
#define BUFFER_SIZE 1024


int clean(struct pollfd *pfds, int fd_count)
{
    if (!pfds)
        return -1;
    for (int i = 0; i < fd_count; i++)
    {
        if (pfds[i].fd >= 0)
            close(pfds[i].fd);
    }
    free(pfds);
    return 0;  
}

// Add new fd to poll
int add_new_client(struct pollfd **pfds, int new_fd, int *fd_count, int *fd_size)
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
void remove_client(struct pollfd pfds[], int i, int *fd_count) {
    pfds[i] = pfds[*fd_count - 1];
    (*fd_count)--;
}

int init_server_socket(uint16_t port)
{
    //Crear el extremo sin dirección, AF_INET = IPv4, SOCK_STREAM = TCP
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1)
        return server_fd;
    int opt = 1;
    int err = setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    if (err == -1)
    {
        perror("setsockopt");
        close(server_fd);
		fprintf(stderr, "TIME_WAIT error \n");//fix
		return err;
	}
    
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
	server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
	server_addr.sin_port = htons(port);

    err = bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr));
    if (err == -1)
    {
		perror("bind");
        close(server_fd);
		fprintf(stderr, "Failed to bind socket to address\n");
		return err;
	}
    // is closed by default 
    err = listen(server_fd, 128); //128 = backlog
    if (err == -1)
    {
        perror("listen");
        close(server_fd);
		fprintf(stderr, "Failed to put socket in passive mode\n");
		return err;
	}
    return server_fd;
}
volatile sig_atomic_t g_running = 1;

void handle_sigint(int sig)
{
    (void)sig;
    g_running = 0;
}
int ft_send_all(int sender_fd, char *buffer, int nbytes)
{
    if (nbytes < 0)
        return -1;
    ssize_t total_sent = 0;
    ssize_t sent = 0;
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

int init_multiple_client(int server_fd)
{
    // 1. Avisar al SO de que NO mate el programa con Ctrl+C
    struct sigaction sa = {0};
    sa.sa_handler = handle_sigint;
    sigaction(SIGINT, &sa, NULL);

    char buffer[BUFFER_SIZE];

    struct sockaddr_in client_addr;
    int fd_size = 5;
    int fd_count = 0;
    int new_fd;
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
            clean(pfds, fd_count);
            return(-1);
        }
        int active_fd = fd_count;
        //revisar que sockets tienes eventos liustos
        for (int i = 0; i < active_fd; i++)
        {
            if(pfds[i].revents & (POLLIN | POLLHUP)) // Verificar si hay datos listos para leer o cierre de conexión 
            {
                //Caso A: new event in socket (server)-> new connection
                if(pfds[i].fd == server_fd)
                {
                    socklen_t addr_len = sizeof(client_addr);
                    new_fd = accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
                    if (new_fd == -1)
                    {
                        perror("Error connecting new client");
                        continue; //sale del bucle for si romper todo
                    }
                    int err = add_new_client(&pfds, new_fd, &fd_count, &fd_size);
                    if (err == -1)
                    {
                        perror("Client not connected");
                        close(new_fd);
                        continue;
                    }
                    printf("New client connected (socket %d)\n", new_fd);
                }
                else //event in a socket (client)-> receive message or desconnection
                {
                    int nbytes = recv(pfds[i].fd, buffer, sizeof(buffer) -1, 0);
                    int sender_fd = pfds[i].fd;
                    if (nbytes == -1)
                    {
                        if (errno == EINTR)
                        {
                            perror("Network error\n");
                            continue;
                        }
                        close(sender_fd);
                        remove_client(pfds, i, &fd_count);
                        active_fd --;
                        i--;
                    }
                    else if (nbytes == 0)
                    {
                        close(sender_fd);
                        remove_client(pfds, i, &fd_count);
                        active_fd--;
                        i--;
                    }
                      
                    else //The data is valid-->resend to the client echoooooooo
                    {
                        buffer[nbytes] = '\0';
                        printf("Socket %d dice: %s", sender_fd, buffer);
                        if (ft_send_all(sender_fd, buffer, nbytes) == -1)
                        {
                            perror("Error sending message");
                            remove_client(pfds, i, &fd_count);
                            active_fd--;
                            close(sender_fd);
                            i--;
                            continue;
                        }
                    }
                }
            }
            // 2. CAPTURA DE ERRORES (Evita el bucle infinito al 100% de CPU)
            else if (pfds[i].revents & (POLLERR | POLLNVAL))
            {
                fprintf(stderr, "Error/FD inválido en socket %d (revents: %d)\n",
                        pfds[i].fd, pfds[i].revents);

                if (pfds[i].fd == server_fd)
                {
                    fprintf(stderr, "Error fatal en el socket del servidor.\n");
                    clean(pfds, fd_count);
                    return -1;
                }

                close(pfds[i].fd);
                remove_client(pfds, i, &fd_count);
                active_fd--;
                i--;
                continue;
            }

        }
    }
    return (clean(pfds, fd_count)); 
}
