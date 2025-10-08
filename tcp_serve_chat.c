#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <errno.h>

#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024
#define PORT 8080

typedef struct {
    int socket;
    char ip[INET_ADDRSTRLEN];
} client_info;

int main() {
    // Crear socket
    int server_socket = socket(AF_INET, SOCK_STREAM, 0); // ipv4, tcp
    if (server_socket < 0) {
        perror("socket() failed");
        return 1;
    }

    // Permitir reutilizar dirección
    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)); // Evitar "Address already in use" debido a cierre abrupto

    // Configurar dirección del servidor
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);

    // Bind - asociar socket con puerto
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

    // Arrays para manejar clientes
    client_info clients[MAX_CLIENTS];
    fd_set master_set; 
    
    
    int max_socket = server_socket; 
    int client_count = 0;

    // multiplexación E/S con select()
    // multiplexar es manejar múltiples conexiones con un solo hilo
    // Inicializar
    FD_ZERO(&master_set);
    FD_SET(server_socket, &master_set);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].socket = -1; // Indica espacio libre
    }

    printf("Waiting for connections...\n");
     // select() monitorea múltiples sockets simultáneamente y nos dice cuáles tienen datos listos para leer.

    while (1) {
        fd_set read_set = master_set; // select() modifica el conjunto que le pasas, marcando solo los descriptores que están listos. Por eso creamos una copia en cada iteración.
        
        struct timeval timeout;
        timeout.tv_sec = 0;
        timeout.tv_usec = 500000; // 500ms

        if (select(max_socket + 1, &read_set, NULL, NULL, &timeout) < 0) {
            perror("select() failed");
            break;
        }
        

        // Verificar nueva conexión
        if (FD_ISSET(server_socket, &read_set)) {
            struct sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            // Cuando select() indica que el server_socket está listo, significa que hay una conexión pendiente. accept():
            int new_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_len);
            if (new_socket < 0) {
                perror("accept() failed");
                continue;
            }
            /*
            1. Extrae la primera conexión de la cola
            2. Crea un nuevo socket para comunicarse con ese cliente específico
            3. Llena client_addr con la información del cliente (IP, puerto)
            */

            // Agregar cliente
            int client_index = -1;
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i].socket == -1) {
                    clients[i].socket = new_socket;
                    inet_ntop(AF_INET, &client_addr.sin_addr, clients[i].ip, INET_ADDRSTRLEN);
                    client_index = i;
                    break;
                }
            }
            // El servidor busca un espacio libre en el array clients[]. Usa -1 como marcador de "slot vacío". inet_ntop() convierte la dirección IP binaria a formato string legible (ej: "192.168.1.100").

            if (client_index == -1) {
                printf("Maximum clients reached. Rejecting connection.\n");
                close(new_socket);
            } else {
                // Añade el nuevo socket al conjunto maestro y actualiza max_socket
                FD_SET(new_socket, &master_set);
                if (new_socket > max_socket) {
                    max_socket = new_socket;
                }
                client_count++;
                printf("New connection from %s (socket %d). Total clients: %d\n", 
                       clients[client_index].ip, new_socket, client_count);
            }
        }

        // Verificar mensajes de clientes
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].socket != -1 && FD_ISSET(clients[i].socket, &read_set)) {
                char buffer[BUFFER_SIZE];
                // Para cada cliente conectado que tiene datos pendientes, recv() lee los datos del socket
                int bytes_received = recv(clients[i].socket, buffer, BUFFER_SIZE - 1, 0);
                // buffer[BUFFER_SIZE - 1] para el null terminator

                if (bytes_received <= 0) {
                    // mostrar paquetes rechazados
                    printf("❌ Paquete rechazado o conexión cerrada de %s\n", clients[i].ip);
                    printf("   Errno: %d (%s)\n", errno, strerror(errno));
                    // Cliente desconectado
                    printf("Client %s disconnected (socket %d)\n", 
                           clients[i].ip, clients[i].socket);
                    FD_CLR(clients[i].socket, &master_set);
                    close(clients[i].socket);
                    clients[i].socket = -1;
                    client_count--;
                } else {
                    // El servidor limpia: remueve el socket del conjunto, lo cierra, y marca el slot como disponible.
                    buffer[bytes_received] = '\0';
                    printf("Message from %s: %s", clients[i].ip, buffer);
                    
                    // Crear mensaje con IP del remitente
                    char forwarded_message[BUFFER_SIZE + 50];
                    snprintf(forwarded_message, sizeof(forwarded_message), 
                            "[%s]: %s", clients[i].ip, buffer);
                    
                    // Reenviar a todos los otros clientes
                    for (int j = 0; j < MAX_CLIENTS; j++) {
                        if (clients[j].socket != -1 && j != i) {
                            send(clients[j].socket, forwarded_message, 
                                strlen(forwarded_message), 0);
                        }
                    }
                }
            }
        }
    }

    // Cleanup
    close(server_socket);
    printf("Server closed.\n");
    return 0;
}
/*
Sistema de retransmisión:

1. Añade terminador nulo al mensaje recibido
2. Crea un mensaje formateado que incluye la IP del remitente
3. Envía este mensaje a todos los demás clientes conectados (excepto al remitente)
*/