// serverSebas_like_Luisa.c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <errno.h>
#include <netdb.h>     // <-- necesario para NI_MAXHOST

#ifndef NI_MAXHOST
#define NI_MAXHOST 1025
#endif

#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024
#define PORT 8080

int main() {
    // Crear socket servidor
    int server_socket = socket(AF_INET, SOCK_STREAM, 0); // ipv4, tcp
    if (server_socket < 0) {
        perror("socket() failed");
        return 1;
    }

    // Permitir reutilizar dirección
    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Configurar dirección del servidor
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);

    // Bind
    printf("Binding to port %d...\n", PORT);
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind() failed");
        close(server_socket);
        return 1;
    }

    // Listen
    printf("Listening...\n");
    if (listen(server_socket, MAX_CLIENTS) < 0) {
        perror("listen() failed");
        close(server_socket);
        return 1;
    }

    char client_ip[FD_SETSIZE][NI_MAXHOST];
    for (int i = 0; i < FD_SETSIZE; ++i) client_ip[i][0] = '\0';

    fd_set master_set;
    FD_ZERO(&master_set);
    FD_SET(server_socket, &master_set);
    int max_socket = server_socket;
    int client_count = 0;

    printf("Waiting for connections...\n");

    while (1) {
        fd_set read_set = master_set;
        struct timeval timeout;
        timeout.tv_sec = 0;
        timeout.tv_usec = 500000; // 500ms

        if (select(max_socket + 1, &read_set, NULL, NULL, &timeout) < 0) {
            perror("select() failed");
            break;
        }

        for (int i = 0; i <= max_socket; ++i) {
            if (!FD_ISSET(i, &read_set)) continue;

            if (i == server_socket) {
                // Nueva conexión
                struct sockaddr_in client_addr;
                socklen_t client_len = sizeof(client_addr);
                int new_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_len);
                if (new_socket < 0) {
                    perror("accept() failed");
                    continue;
                }

                // Guardar IP usando fd como índice 
                inet_ntop(AF_INET, &client_addr.sin_addr, client_ip[new_socket], NI_MAXHOST);

                // Añadir al conjunto maestro y actualizar max_socket
                FD_SET(new_socket, &master_set);
                if (new_socket > max_socket) max_socket = new_socket;
                client_count++;
                printf("New connection from %s (socket %d). Total clients: %d\n",
                       client_ip[new_socket], new_socket, client_count);
            } else {
                // Datos desde un cliente existente
                char buffer[BUFFER_SIZE];
                int bytes_received = recv(i, buffer, BUFFER_SIZE - 1, 0);
                if (bytes_received <= 0) {
                    // Cliente desconectado o error
                    if (bytes_received == 0) {
                        printf("Connection closed by %s (socket %d)\n",
                               client_ip[i][0] ? client_ip[i] : "(unknown)", i);
                    } else {
                        printf("❌ Paquete rechazado o recv error de %s (socket %d)\n",
                               client_ip[i][0] ? client_ip[i] : "(unknown)", i);
                        printf("   Errno: %d (%s)\n", errno, strerror(errno));
                    }

                    // Limpiar
                    FD_CLR(i, &master_set);
                    close(i);
                    client_ip[i][0] = '\0';
                    client_count--;

                    // Si cerramos el socket que era max_socket, reajustar max_socket
                    if (i == max_socket) {
                        while (max_socket > 0 && !FD_ISSET(max_socket, &master_set)) {
                            max_socket--;
                        }
                    }
                } else {
                    // Mensaje válido: reenviar a otros clientes
                    buffer[bytes_received] = '\0';
                    printf("Message from %s: %s", client_ip[i][0] ? client_ip[i] : "(unknown)", buffer);

                    char forwarded_message[BUFFER_SIZE + 50];
                    int n = snprintf(forwarded_message, sizeof(forwarded_message), "[%s]: %s",
                                     client_ip[i][0] ? client_ip[i] : "(unknown)", buffer);
                    if (n < 0) n = 0;

                    for (int j = 0; j <= max_socket; ++j) {
                        if (j == server_socket || j == i) continue;
                        if (FD_ISSET(j, &master_set)) {
                            send(j, forwarded_message, n, 0);
                        }
                    }
                }
            }
        } // for fds
    } // while

    // cleanup
    close(server_socket);
    printf("Server closed.\n");
    return 0;
}
