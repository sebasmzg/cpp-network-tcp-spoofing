#include <sys/types.h>   // Libreria para definir tipos de datos
#include <sys/socket.h>  // Funciones para manejar sockets (básico en programación de redes)
#include <netinet/in.h>  // Define las estructuras para direcciones IPV4
#include <arpa/inet.h>   // Da utilidades para convertir direcciones IP entre formatos (muestra IPs legibles)
#include <netdb.h>       // Funciones como getnameinfo, que convierten direcciones IP en cadenas
#include <unistd.h>      // Funciones POSIX: close(), read(), write(), fork()
#include <errno.h>       // Muestra mensajes de error legibles

#include <stdio.h>
#include <string.h>

// Definiciones necesarias para Linux
#define ISVALIDSOCKET(s) ((s) >= 0)
#define CLOSESOCKET(s) close(s)
#define SOCKET int
#define GETSOCKETERRNO() (errno)

int main() {
    printf("Configuring local address...\n");
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;       /* IPv4 */
    hints.ai_socktype = SOCK_STREAM; /* TCP */
    hints.ai_flags = AI_PASSIVE;     /* for bind */

    struct addrinfo *bind_address;
    if (getaddrinfo(0, "8080", &hints, &bind_address)) {
        fprintf(stderr, "getaddrinfo() failed. (%d)\n", GETSOCKETERRNO());
        return 1;
    }

    printf("Creating socket...\n");
    SOCKET socket_listen = socket(bind_address->ai_family,
                                  bind_address->ai_socktype,
                                  bind_address->ai_protocol);
    if (!ISVALIDSOCKET(socket_listen)) {
        fprintf(stderr, "socket() failed. (%d)\n", GETSOCKETERRNO());
        return 1;
    }

    // Opción para reutilizar el puerto inmediatamente
    int option = 1;
    setsockopt(socket_listen, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option));

    printf("Binding...\n");
    if (bind(socket_listen, bind_address->ai_addr, bind_address->ai_addrlen)) {
        fprintf(stderr, "bind() failed. (%d)\n", GETSOCKETERRNO());
        return 1;
    }
    freeaddrinfo(bind_address);

    printf("Listening...\n");
    if (listen(socket_listen, 10) < 0) {
        fprintf(stderr, "listen() failed. (%d)\n", GETSOCKETERRNO());
        return 1;
    }

    /* tabla para guardar la IP de cada descriptor de socket */
    char client_ip[FD_SETSIZE][NI_MAXHOST];
    for (int i = 0; i < FD_SETSIZE; ++i) client_ip[i][0] = '\0';

    fd_set master;
    FD_ZERO(&master);
    FD_SET(socket_listen, &master);
    SOCKET max_socket = socket_listen;

    printf("Waiting for connections...\n");

    while (1) {
        fd_set reads = master;
        if (select(max_socket + 1, &reads, 0, 0, 0) < 0) {
            fprintf(stderr, "select() failed. (%d)\n", GETSOCKETERRNO());
            return 1;
        }

        for (SOCKET i = 0; i <= max_socket; ++i) {
            if (!FD_ISSET(i, &reads)) continue;

            if (i == socket_listen) {
                /* Nueva conexión entrante */
                struct sockaddr_storage client_address;
                socklen_t client_len = sizeof(client_address);
                SOCKET socket_client = accept(socket_listen,
                                              (struct sockaddr*)&client_address,
                                              &client_len);
                if (!ISVALIDSOCKET(socket_client)) {
                    fprintf(stderr, "accept() failed. (%d)\n", GETSOCKETERRNO());
                    return 1;
                }

                FD_SET(socket_client, &master);
                if (socket_client > max_socket) max_socket = socket_client;

                /* Guardar la IP en la tabla para poder usarla luego */
                getnameinfo((struct sockaddr*)&client_address, client_len,
                            client_ip[socket_client], sizeof(client_ip[socket_client]),
                            0, 0, NI_NUMERICHOST);
                printf("New connection from %s (socket %d)\n", client_ip[socket_client], socket_client);

            } else {
                /* Mensaje desde cliente existente */
                char read[4096];
                int bytes_received = recv(i, read, sizeof(read), 0);
                if (bytes_received < 1) {
                    /* cliente desconectó */
                    printf("Connection closed by %s (fd %d)\n",
                           client_ip[i][0] ? client_ip[i] : "(unknown)", i);
                    FD_CLR(i, &master);
                    CLOSESOCKET(i);
                    client_ip[i][0] = '\0';
                    continue;
                }

                /* Mostrar mensaje en el servidor */
                printf("Message from %s: %.*s\n",
                client_ip[i][0] ? client_ip[i] : "?",bytes_received, read);


                /* Preparar mensaje que incluya la IP del emisor */
                char message[4096 + NI_MAXHOST + 8];
                int n = snprintf(message, sizeof(message), "[%s] %.*s",
                                 client_ip[i][0] ? client_ip[i] : "?",
                                 bytes_received, read);
                if (n < 0) n = 0;

                /* Reenviar a todos los demás clientes */
                for (SOCKET j = 0; j <= max_socket; ++j) {
                    if (j == socket_listen || j == i) continue;
                    if (FD_ISSET(j, &master)) {
                        send(j, message, n, 0);
                    }
                }
            }
        } /* end for sockets */
    } /* end while */

    printf("Closing listening socket...\n");
    CLOSESOCKET(socket_listen);
    printf("Finished.\n");
    return 0;
}