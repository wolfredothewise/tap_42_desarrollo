#ifndef TAP_SERVER_H
# define TAP_SERVER_H
#include <stdint.h>
#define BUFFER_SIZE 1024
#define PORT 4242


char *read_file_to_string(const char *filepath);

//socket
int init_server_socket(uint16_t port);
int run_server_loop(int server_fd);
#endif