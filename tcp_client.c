#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <stdlib.h>

#define BUFFER_SIZE 4096

/*
* tcp_client.c
* Simple TCP client that connects to a server, sends messages, and receives responses.
*Usage: ./tcp_client <hostname> <port>
*/
int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "usage: tcp_client hostname port\n");
        return 1;
    }

    // Crear socket
    // no necesita bind() o listen() ya que el cliente solo se conecta, no escucha conexiones.
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket() failed");
        return 1;
    }

    // Configurar dirección del servidor
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(atoi(argv[2])); // string to int y convertir a network byte order
    
    // convertir direccion IP de string a binario
    if (inet_pton(AF_INET, argv[1], &server_addr.sin_addr) <= 0) {
        perror("Invalid address");
        close(sock);
        return 1;
    }

    // Conectar al servidor
    printf("Connecting to %s:%s...\n", argv[1], argv[2]);
    // connect() establece la conexión TCP con el servidor.
    if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect() failed");
        close(sock);
        return 1;
    }
    /*
    1. Inicia el three-way handshake TCP (SYN, SYN-ACK, ACK)
    2. Bloquea hasta que la conexión se establece o falla
    3. Una vez exitosa, el socket está listo para send() y recv()
    */

    printf("Connected. Type messages and press enter to send.\n");

    // Loop principal
    fd_set reads;
    char buffer[BUFFER_SIZE];
    
    while (1) {
        FD_ZERO(&reads);
        FD_SET(sock, &reads);
        FD_SET(0, &reads);  // stdin

        struct timeval timeout = {0, 100000};  // 100ms para retorno de select()
        // manejar dos fuentes de entrada simmultaneamente: el socket y la entrada estándar (stdin).
        // Esto permite al usuario escribir mensajes mientras también recibe mensajes del servidor.
        if (select(sock + 1, &reads, NULL, NULL, &timeout) < 0) {
            perror("select() failed");
            break;
        }

        // Recibir datos del servidor
        if (FD_ISSET(sock, &reads)) {
            int bytes = recv(sock, buffer, BUFFER_SIZE - 1, 0);
            if (bytes <= 0) {
                printf("Connection closed by server.\n");
                break;
            }
            buffer[bytes] = '\0';
            printf("Received: %s", buffer);
        }

        // Leer input del usuario
        if (FD_ISSET(0, &reads)) {
            if (!fgets(buffer, BUFFER_SIZE, stdin)) break; // leer linea completa 
            
            int bytes_sent = send(sock, buffer, strlen(buffer), 0); // cliente envía inmediatamente lo que el usuario escribe. 
            if (bytes_sent < 0) {
                perror("send() failed");
                break;
            }
        }
    }

    close(sock); // cerrar el socket al terminar
    printf("Disconnected.\n");
    return 0;
}
