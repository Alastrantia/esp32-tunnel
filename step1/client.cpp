#include <netdb.h>
#include <arpa/inet.h>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <unistd.h>


int main() {
    struct addrinfo hints;
    /* zeroes the entire space in hints' address to fix garbage*/

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    
    struct addrinfo *res;
    int err = getaddrinfo("example.com", "80", &hints, &res);

    if (err != 0) {
        fprintf(stderr, "%s\n", gai_strerror(err));
        return 1;
    }


    struct addrinfo *next_address = res;

    while (next_address != NULL) {
        /* oky obsessive comments again, pointer to ip address is extracted from addrinfo*/
        struct sockaddr_in *ip_addr = (struct sockaddr_in *) (*next_address).ai_addr;
        /* pointer to next_address is set to pointer to next addres from content from where next_address currently points */
        /* i was getting segfaults here because i kept the struct addrinfo in front and i was shadowing over the variable in the higher scope!*/
        next_address = (*next_address).ai_next;
        /* i dont currently understand the purpose of this hm, is it a location where AF_INET writes the ip too? but no it would be passed as a pointer then
        correction: yes indeed, giving arrays to a function as parameters gives a pointer to the first element */
        char ip[INET_ADDRSTRLEN];

        /* address of sin_addr on pointer to ip address gets passed to inet_ntop to print it*/
        printf("%s \n", inet_ntop(AF_INET, &(*ip_addr).sin_addr, ip, sizeof(ip)));
    }

    /* IPv4, TCP, 0 = default protocol*/
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd == -1) {
        fprintf(stderr, "Fehler: Erstellung des Sockets fehlgeschlagen\n");
        perror("socket");
        freeaddrinfo(res);
        return 1;
    }

    /* lazy solution for now: just use the first address from the original response that is still not freed*/
    int r = connect(fd, (*res).ai_addr, (*res).ai_addrlen);
    
    if (r == -1) {
        fprintf(stderr, "Fehler: TCP-Verbindung fehlgeschlagen\n");
        perror("connect");
        close(fd);
        freeaddrinfo(res);
        return 1;
    }

    printf("verbindung erfolgreich!\n");

    char request_content[] = "GET / HTTP/1.1\r\n"
     "Host: example.com\r\n" 
     "Connection: close\r\n"
     "\r\n";

    /* switching to strlen because sizeof() counts the nullterminator*/
    size_t content_length = strlen(request_content);
    ssize_t request = send(fd, request_content, content_length, 0);

    if (request == -1) {
        fprintf(stderr, "HTTP-request fehlgeschlagen\n");
        perror("send");
        close(fd);
        freeaddrinfo(res);
        return 1;
    }

    printf("HTTP-Anfrage erfolgreich:\n %zd bytes gesendet\n\n", request);

    char response_buffer[4096];
    ssize_t recv_status = 1;
    ssize_t total_byte_count = 0;

    while (recv_status != 0) {
        recv_status = recv(fd, response_buffer, sizeof(response_buffer), 0);
        printf("recv gab zurück: %zd\n", recv_status);

        if (recv_status == -1) {
            fprintf(stderr, "Fehler beim Empfangen der Antwort\n");
            perror("recv");
            close(fd);
            freeaddrinfo(res);
            return 1;
        }

        printf("pufffer:\n %.*s\n", (int) recv_status, response_buffer);

        total_byte_count += recv_status;
    }

    printf("insgesamt %zd bytes erhalten\n", total_byte_count);

    
    close(fd);
    
    /* i found the -> way of writing kind of confusing for now, so i'd rather do it with * and the attribute normally
    printf("%s \n", inet_ntop(AF_INET, &(*addr).sin_addr, ip, sizeof(ip))); */
    freeaddrinfo(res);

    return 0;
}