#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <arpa/inet.h>
#include "../common.h"
#include <time.h>
/*------------------------------------------------------------
 * Función: enviar_data
 * Envia el contenido de un archivo en bloques usando
 * el protocolo de espera y confirmacion
 *------------------------------------------------------------*/
void enviar_data(FILE *fp, int sockfd, struct sockaddr_in direccion_cliente) {
    //----------timer
    double tiempo_limite=5.0; //segundos
    clock_t inicio = clock(); //almacena el tiempo de inicio
    //---------------


    // creamos un buffer de bytes lo suficientemente grande para la cabecera y los datos.
    char buffer[sizeof(struct header) + PAYLOAD_SIZE];

    //creamos punteros para acceder fácilmente a las partes del buffer.
    struct header *hdr = (struct header *)buffer;   // El inicio del buffer es la cabecera.
    char *payload = buffer + sizeof(struct header); // Lo que viene después de la cabecera son los datos.

    socklen_t addr_size = sizeof(direccion_cliente);
    size_t bytes_leidos;
    uint32_t seq_num = 0; // Número de secuencia del paquete a ENVIAR

    int n;
    char ack_buffer[sizeof(struct header)];
    struct header *ack_hdr = (struct header *)ack_buffer;

    // Bucle principal: lee un bloque y se asegura de que llegue antes de leer el siguiente.
    while (1) {
        
        //Leemos el bloque de datos del archivo
        bytes_leidos = fread(payload, 1, PAYLOAD_SIZE, fp);

        // Preparamos la cabecera del paquete de datos
        hdr->nseq = seq_num;
        hdr->len = bytes_leidos;

        // Bucle de enviar y esperar 
        //    Este bucle se repite hasta que se reciba el numero de secuencia correcto.
        while (1) {
            
            // Enviar el paquete (datos o fin)
            if (bytes_leidos > 0) {
                printf("[ENVIANDO] Paquete #%u con %zu bytes.\n", seq_num, bytes_leidos);
                if (sendto(sockfd, buffer, sizeof(struct header) + bytes_leidos, 0, (struct sockaddr*)&direccion_cliente, addr_size) == -1) {
                    perror("[ERROR] enviando datos al cliente.");
                    exit(1);
                }
            } else {
                // Es el fin. Enviar paquete final (len=0)
                printf("[ENVIANDO] Paquete final #%u (FIN).\n", seq_num);
                sendto(sockfd, buffer, sizeof(struct header), 0, (struct sockaddr*)&direccion_cliente, addr_size);
            }

            // espear confirmación del cliente
            n = recvfrom(sockfd, ack_buffer, sizeof(ack_buffer), 0, (struct sockaddr*)&direccion_cliente, &addr_size);
            if (n < 0) {
                perror("[ERROR] recvfrom esperando ACK");
                continue; // Reintentar envío
            }
            //-------timer
            while (((double)(clock() - inicio) / CLOCKS_PER_SEC) < tiempo_limite)
                {
                    if (((double)(clock() - inicio) / CLOCKS_PER_SEC) < tiempo_limite)
                    {}else
                    {
                        printf("\n[TIEMPO AGOTADO] No se recibio confirmacion para el paquete #%u. \n ADIOS...\n", seq_num);
                        exit(2);
                    }
                    

                    
                    
                }
            //---------------
            //Validar la confirmación recibida
            //    Esperamos una confirmacion que pida el *siguiente* paquete (seq_num + 1)
            if (n >= sizeof(struct header) && ack_hdr->nseq == seq_num + 1) {
                // "confirmacion" Correcto. Salimos del bucle de espera.
                printf("[CONFIRMACION RECIBIDA] Cliente confirma #%u, espera #%u.\n", seq_num, ack_hdr->nseq);
                break; // Salir del bucle while de espera de confirmación
            } else {
                // confirmacion Incorrecto. Reenviar el paquete actual.
                uint32_t nseq_recibido = (n >= sizeof(struct header)) ? ack_hdr->nseq : -1;
                printf("[CONFIRMACION INVALIDA] Se esperaba CONFIRMACION para #%u (nseq %u), pero se recibió nseq %u.\n", 
                       seq_num, seq_num + 1, nseq_recibido);
                printf("[REENVIANDO] Paquete #%u.\n", seq_num);
                // No salimos del bucle, se reenviara el paquete actual.
            }
        } // Fin del bucle de espera de confirmación

        seq_num++;

        if (bytes_leidos == 0) {
            break; // Salir del bucle principal de lectura y envío de datos
        }
    }

    fclose(fp);
    printf("[FINALIZADO] Envío de archivo completado. Total de paquetes: %u\n", seq_num);
}


int main() {
    char *ip = IP;
    int port = PORT;

    int socket_servidor;
    struct sockaddr_in server_addr, direccion_cliente;
    socklen_t addr_size;
    char buffer_nombre_archivo[512];
    int n;

    socket_servidor = socket(AF_INET, SOCK_DGRAM, 0); /* Creamos el socket UDP */
    if (socket_servidor < 0) {
        perror("[ERROR] creando socket servidor.");
        exit(1);
    }

    /* Definimos la dirección y el puerto del servidor */
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    server_addr.sin_addr.s_addr = inet_addr(ip);

    /* Asignamos dirección IP y puerto al socket */
    if (bind(socket_servidor, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("[ERROR] en la asignación del socket (bind).");
        exit(1);
    }

    printf("[INICIANDO] Servidor UDP esperando la solicitud de un archivo...\n");

    /* Esperamos a recibir el nombre del archivo del cliente */
    addr_size = sizeof(direccion_cliente);
    bzero(buffer_nombre_archivo, 512);
    n = recvfrom(socket_servidor, buffer_nombre_archivo, 512, 0, (struct sockaddr*)&direccion_cliente, &addr_size);
    if (n < 0) {
        perror("[ERROR] recibiendo nombre de archivo del cliente.");
        exit(1);
    }
    printf("[SOLICITUD] Cliente solicita el archivo: %s\n", buffer_nombre_archivo);

    /* Abrimos el archivo solicitado para enviarlo en modo lectura binaria ("rb") */
    FILE *fp = fopen(buffer_nombre_archivo, "rb");
    if (fp == NULL) {
        // Si el archivo no se encuentra, notifica al cliente
        perror("[ERROR] abriendo el archivo solicitado");

        // NO esperamos ACK por este paquete, el cliente simplemente verá el error y cerrará.
        char err_buffer[sizeof(struct header)];
        struct header *err_hdr = (struct header *)err_buffer;
        err_hdr->nseq = 0;
        err_hdr->len = 0; 
        sendto(socket_servidor, err_buffer, sizeof(struct header), 0, (struct sockaddr*)&direccion_cliente, addr_size);
    } else {
        // Si el archivo se encuentra, inicia la transferencia 
        enviar_data(fp, socket_servidor, direccion_cliente);
    }

    printf("[CERRANDO] Servidor desconectado.\n");
    close(socket_servidor); /* Finalizamos el servidor */
    return 0;
}