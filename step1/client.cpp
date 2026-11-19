#include <netdb.h>
#include <arpa/inet.h>
#include <cstring>
#include <cstdint>
#include <cstdio>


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

    #if 0
        /* 
        ARGH I CANT WRAP MY HEAD AROUND IT
        so this extracts the pointer to the actual IP address in the response from the server
        */
        struct sockaddr_in *ip_addr = (struct sockaddr_in *) (*res).ai_addr;
        /* now i extract the pointer to the next address too*/
        struct addrinfo *next_address = (*res).ai_next;
        /* the next address is also an addrinfo struct, so just repeat this until the next address is NULL*/
        struct sockaddr_in *ip_addr2 = (struct sockaddr_in *) (*next_address).ai_addr;
        /* okay now how do i put this in a loop cleanly*/
    #endif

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
    
    /* i found the -> way of writing kind of confusing for now, so i'd rather do it with * and the attribute normally
    printf("%s \n", inet_ntop(AF_INET, &(*addr).sin_addr, ip, sizeof(ip))); */
    freeaddrinfo(res);

    return 0;
}