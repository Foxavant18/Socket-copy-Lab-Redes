#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <arpa/inet.h>
#include "../common.h"
#include <time.h>
/*------------------------------------------------------------
 * Función: recibir_archivo
 * Recibe datos del servidor, los escribe en un archivo
 * y envía CONFIRMACIONES
 *------------------------------------------------------------*/
void recibir_archivo(int sockfd, const char *filename) {
    //-------TIMER
    double tiempo_limite=10.0; //segundos
    clock_t inicio = clock(); //almacena el tiempo de inicio
    //------------
    FILE *fp;
    int n;
    // creamos un buffer de bytes lo suficientemente grande.
    char buffer[sizeof(struct header) + PAYLOAD_SIZE];

    // creamos punteros que apuntarán a las partes del buffer una vez recibido.
    struct header *hdr = (struct header *)buffer;
    char *payload = buffer + sizeof(struct header);

    struct sockaddr_in addr;
    socklen_t addr_size = sizeof(addr);
    uint32_t num_seq_esperado = 0;

    // Paquete de ACK que reutilizaremos
    struct header ack_packet;
    ack_packet.len = 0; // Los ACKs no llevan payload

    fp = fopen(filename, "wb"); //ABRIMOS EL ARCHIVO PARA ESCRITURA BINARIA
    if (fp == NULL) {
        perror("[ERROR] creando archivo");
        exit(1);
    }

    while (1) { /* bucle para recibir todos los paquetes */

        n = recvfrom(sockfd, buffer, sizeof(buffer), 0, (struct sockaddr*)&addr, &addr_size); /* Recibimos la información del servidor */
        if (n <= 0) {
            break;
        }

        // verificamos si el paquete recibido es el que esperábamos
        if (hdr->nseq == num_seq_esperado) {
            
            // Paquete esperado CORRECTO

            if (hdr->len == 0) {
                // PAQUETE FINAL (len=0) 
                if (num_seq_esperado == 0) {
                     printf("[ERROR] El servidor no encontró el archivo o está vacío.\n");
                     remove(filename); // Borramos el archivo vacío
                } else {
                     printf("[FINALIZADO] Archivo recibido correctamente.\n");
                }
                
                // Enviar el paquete final
                ack_packet.nseq = num_seq_esperado + 1;
                printf("[CONFIRMACION ENVIADA] Confirmando paquete final #%u.\n", num_seq_esperado);
                sendto(sockfd, &ack_packet, sizeof(struct header), 0, (struct sockaddr*)&addr, addr_size);
                
                break; // Salir del bucle
            }

            // PAQUETE DE DATOS NORMAL 
            // escribimos los datos usando el puntero 'payload'
            fwrite(payload, 1, hdr->len, fp);
            printf("[RECIBIENDO] Paquete #%u con %u bytes.\n", hdr->nseq, hdr->len);
            
            
            // Enviar solicitando el siguiente paquete
            ack_packet.nseq = num_seq_esperado + 1;
            printf("[CONFIRMACION ENVIADA] Confirmando #%u, esperando #%u.\n", num_seq_esperado, ack_packet.nseq);
            sendto(sockfd, &ack_packet, sizeof(struct header), 0, (struct sockaddr*)&addr, addr_size);
            while (((double)(clock() - inicio) / CLOCKS_PER_SEC) < tiempo_limite)
            {
                //espera de PRUEBA
            }
            num_seq_esperado++; // Avanzamos al siguiente número de secuencia

        } else {
            // PAQUETE FUERA DE ORDEN 
            printf("[WARNING] Paquete fuera de orden. Se esperaba #%u pero se recibió #%u. Descartado.\n", 
                   num_seq_esperado, hdr->nseq);
            
            // El servidor puede no haber recibido nuestra ultima confirmación.
            // Reenviamos la confirmación del último paquete correcto.
            // Si el paquete esta adentado el servidor lo ignorará.
            // Si fue un paquete antiguo, el servidor reenviará el paquete correcto.
            
            ack_packet.nseq = num_seq_esperado; // esperando el paquete que solicitamos
            printf("[ACK RE-ENVIADO] Sigo esperando #%u.\n", num_seq_esperado);
            sendto(sockfd, &ack_packet, sizeof(struct header), 0, (struct sockaddr*)&addr, addr_size);
            
            // seguimos esperando el mismo.
            //NO incrementamos num_seq_esperado
        }
    }

    fclose(fp); /* Cerramos el archivo */
}

int main() {
    char *ip = IP;
    int port = PORT;
    int socket_cliente;
    struct sockaddr_in server_addr;
    char nombre_archivo[256];

    /* Solicitamos al usuario el nombre del archivo */
    printf("Ingrese un nombre de archivo: ");
    scanf("%255s", nombre_archivo);

    socket_cliente = socket(AF_INET, SOCK_DGRAM, 0); /* Creamos socket UDP */
    if (socket_cliente < 0) {
        perror("[ERROR] creando socket cliente.");
        exit(1);
    }

    /* Definimos la dirección del servidor */
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    server_addr.sin_addr.s_addr = inet_addr(ip);

    /* Enviamos el nombre del archivo solicitado al servidor */
    sendto(socket_cliente, nombre_archivo, strlen(nombre_archivo) + 1, 0, (struct sockaddr*)&server_addr, sizeof(server_addr));
    printf("[SOLICITADO] Archivo '%s' solicitado al servidor...\n", nombre_archivo);

    /* Recibimos y guardamos el archivo enviado por el servidor */
    recibir_archivo(socket_cliente, nombre_archivo);

    printf("[CERRANDO] Cliente desconectado.\n");
    close(socket_cliente); /* Finalizamos la conexión */
    return 0;
}