#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define DEFAULT_HOST "127.0.0.1"
#define DEFAULT_PORT 4242
#define CLI_BUF_SIZE 4096

static volatile sig_atomic_t	g_cli_running = 1;

static void	handle_sigint(int sig)
{
	(void)sig;
	g_cli_running = 0;
}

static int	send_all(int fd, const char *buf, size_t len)
{
	size_t	total;
	ssize_t	sent;

	total = 0;
	while (total < len)
	{
		sent = send(fd, buf + total, len - total, MSG_NOSIGNAL);
		if (sent <= 0)
		{
			if (sent == -1 && errno == EINTR)
				continue ;
			return (-1);
		}
		total += (size_t)sent;
	}
	return (0);
}

static int	connect_to_server(const char *host, uint16_t port)
{
	int					sock_fd;
	struct sockaddr_in	addr;

	sock_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (sock_fd == -1)
	{
		perror("socket");
		return (-1);
	}
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	if (inet_pton(AF_INET, host, &addr.sin_addr) <= 0)
	{
		fprintf(stderr, "Invalid IPv4 address: %s\n", host);
		close(sock_fd);
		return (-1);
	}
	if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
	{
		perror("connect");
		close(sock_fd);
		return (-1);
	}
	return (sock_fd);
}

static int	handle_server_data(int sock_fd, char *acc, size_t *acc_len)
{
	char	chunk[1024];
	ssize_t	nbytes;
	char	*nl;
	size_t	line_len;
	size_t	rem;

	nbytes = recv(sock_fd, chunk, sizeof(chunk) - 1, 0);
	if (nbytes <= 0)
	{
		if (nbytes == -1 && errno == EINTR)
			return (0);
		printf("\n[Disconnected from server]\n");
		return (-1);
	}
	if (*acc_len + (size_t)nbytes >= CLI_BUF_SIZE)
		*acc_len = 0;
	memcpy(acc + *acc_len, chunk, (size_t)nbytes);
	*acc_len += (size_t)nbytes;
	acc[*acc_len] = '\0';
	while ((nl = memchr(acc, '\n', *acc_len)) != NULL)
	{
		line_len = (size_t)(nl - acc);
		*nl = '\0';
		printf("< %s\n", acc);
		fflush(stdout);
		rem = *acc_len - (line_len + 1);
		if (rem > 0)
			memmove(acc, nl + 1, rem);
		*acc_len = rem;
		acc[*acc_len] = '\0';
	}
	return (0);
}

static int	handle_stdin_input(int sock_fd)
{
	char	line[1024];
	size_t	len;

	if (!fgets(line, sizeof(line), stdin))
		return (-1);
	len = strlen(line);
	if (len == 0)
		return (0);
	if (line[len - 1] != '\n' && len + 1 < sizeof(line))
	{
		line[len] = '\n';
		line[len + 1] = '\0';
		len++;
	}
	if (send_all(sock_fd, line, len) == -1)
	{
		perror("send");
		return (-1);
	}
	return (0);
}

static void	run_cli_loop(int sock_fd)
{
	struct pollfd	pfds[2];
	char			recv_acc[CLI_BUF_SIZE];
	size_t			acc_len;

	acc_len = 0;
	pfds[0].fd = STDIN_FILENO;
	pfds[0].events = POLLIN;
	pfds[1].fd = sock_fd;
	pfds[1].events = POLLIN;
	while (g_cli_running)
	{
		if (poll(pfds, 2, -1) < 0)
		{
			if (errno == EINTR)
				continue ;
			perror("poll");
			break ;
		}
		if (pfds[1].revents & (POLLIN | POLLHUP | POLLERR))
		{
			if (handle_server_data(sock_fd, recv_acc, &acc_len) == -1)
				break ;
		}
		if (pfds[0].revents & POLLIN)
		{
			if (handle_stdin_input(sock_fd) == -1)
				break ;
		}
	}
}

int	main(int argc, char **argv)
{
	const char		*host;
	uint16_t		port;
	int				sock_fd;
	struct sigaction	sa;

	host = (argc >= 2) ? argv[1] : DEFAULT_HOST;
	port = (argc >= 3) ? (uint16_t)atoi(argv[2]) : DEFAULT_PORT;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handle_sigint;
	sigaction(SIGINT, &sa, NULL);
	sock_fd = connect_to_server(host, port);
	if (sock_fd == -1)
		return (1);
	printf("Connected to %s:%u (RFC 42TAP CLI). Type commands or QUIT.\n",
		host, port);
	run_cli_loop(sock_fd);
	close(sock_fd);
	return (0);
}