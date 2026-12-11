#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define DEFAULT_PORT 12345
#define BUFFER_SIZE 4096

static volatile sig_atomic_t was_sighup = 0;

static void sighup_handler(int signal_number)
{
    (void)signal_number;
    was_sighup = 1;
}

int main(int argc, char *argv[])
{
    int port = DEFAULT_PORT;
    if (argc > 1) {
        port = atoi(argv[1]);
        if (port <= 0 || port > 65535) {
            fprintf(stderr, "Invalid port number\n");
            return EXIT_FAILURE;
        }
    }

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1) {
        perror("setsockopt");
        close(server_fd);
        return EXIT_FAILURE;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((uint16_t)port);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, 16) == -1) {
        perror("listen");
        close(server_fd);
        return EXIT_FAILURE;
    }

    printf("Server listening on port %d (PID %d)\n", port, getpid());
    fflush(stdout);

    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = sighup_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;

    if (sigaction(SIGHUP, &action, NULL) == -1) {
        perror("sigaction");
        close(server_fd);
        return EXIT_FAILURE;
    }

    sigset_t blocked_mask;
    sigset_t original_mask;
    sigemptyset(&blocked_mask);
    sigaddset(&blocked_mask, SIGHUP);

    if (sigprocmask(SIG_BLOCK, &blocked_mask, &original_mask) == -1) {
        perror("sigprocmask");
        close(server_fd);
        return EXIT_FAILURE;
    }

    int client_fd = -1;          
    char buffer[BUFFER_SIZE];

    for (;;) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd, &read_fds);
        if (client_fd != -1)
            FD_SET(client_fd, &read_fds);

        int max_fd = server_fd;
        if (client_fd > max_fd)
            max_fd = client_fd;

        int ready = pselect(max_fd + 1, &read_fds, NULL, NULL, NULL, &original_mask);

        if (ready == -1) {
            if (errno == EINTR) {
                if (was_sighup) {
                    was_sighup = 0;
                    printf("Received SIGHUP\n");
                    fflush(stdout);
                }
                continue;   
            } else {
                perror("pselect");
                break;
            }
        }

        if (was_sighup) {
            was_sighup = 0;
            printf("Received SIGHUP\n");
            fflush(stdout);
        }

        if (FD_ISSET(server_fd, &read_fds)) {
            int new_fd = accept(server_fd, NULL, NULL);
            if (new_fd == -1) {
                perror("accept");
            } else {
                printf("New connection accepted (fd=%d)\n", new_fd);
                fflush(stdout);

                if (client_fd == -1) {
                    client_fd = new_fd;          
                } else {
                    close(new_fd);               
                    printf("Extra connection closed\n");
                    fflush(stdout);
                }
            }
        }

        if (client_fd != -1 && FD_ISSET(client_fd, &read_fds)) {
            ssize_t n = recv(client_fd, buffer, sizeof(buffer), 0);

            if (n > 0) {
                printf("Received %zd bytes\n", n);
                fflush(stdout);
            } else if (n == 0) {
                printf("Client disconnected\n");
                fflush(stdout);
                close(client_fd);
                client_fd = -1;
            } else {
                if (errno != EINTR) {
                    perror("recv");
                    close(client_fd);
                    client_fd = -1;
                }
            }
        }
    }

    if (client_fd != -1)
        close(client_fd);
    close(server_fd);
    sigprocmask(SIG_SETMASK, &original_mask, NULL);

    return EXIT_SUCCESS;
}