#include <psa/crypto.h>
#include <cstdio>
#include <cstdint>
#include <netdb.h>
#include <arpa/inet.h>
#include <mbedtls/ssl.h>
#include <mbedtls/error.h>
#include <unistd.h>
#include <cstring>
/* not using mbedTLS networking stack, had to add this for error constants*/
#include <mbedtls/net_sockets.h>

/*
Command to compile script on my computer:
clang++ -Wall -Wextra -std=c++17 -o tls tls.cpp -I /opt/homebrew/opt/mbedtls/include/ -L /opt/homebrew/opt/mbedtls/lib/ -ltfpsacrypto -lmbedtls -lmbedx509 && ./tls

How can i fix VS Code underlining the #include because it can't find the header files?
it says i should change inlcudePath but where? ill figure it out later

my file wasnt compiling because this COMMENT contained the comment start symbols -_-
*/


int my_send(void *ctx, const unsigned char *buf, size_t len) {
    /* at least i learned that you cant just dereference void* pointers, so you need to cast it as a type-pointer and then dereference that!*/
    int fd = *((int *)ctx);

    /*ok i googled and i was gonna make a struct with my request data and pass a pointer to that but i just need to be a dumb pipe and send *buf*/
    ssize_t status = send(fd, (const char *) buf, len, 0);

    if (status == -1) {
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }
    return (int) status;
}

int my_recv(void *ctx, unsigned char *buf, size_t len) {
    /* do i need to loop the receiving and keep another second internal buffer here or does mbedTLS do it on the outside of this function? */
    int fd = *((int *) ctx);

    ssize_t status = recv(fd, (char *) buf, len, 0);

    if (status == -1) {
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }
    return (int) status;
    /* should you keep the cast on the buffer even if you need to pass the pointer anyways?*/
}

int main() {
    int crypto_status = psa_crypto_init();

    if (crypto_status == -1) {
        fprintf(stderr, "Fehler: PSA-Crypto konnte nicht initialisiert werden\n");
        perror("psa_crypto_init");
    }

    printf("PSA bereit: %d\n", crypto_status);

    struct addrinfo hints;

    /* WHY IS MEMSET IN CSTRING?? */
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    
    struct addrinfo *res;
    /* port 443 this time for HTTPS */
    int err = getaddrinfo("example.com", "443", &hints, &res);

    if (err != 0) {
        fprintf(stderr, "%s\n", gai_strerror(err));
        return 1;
    }
    

    mbedtls_x509_crt crt;
    mbedtls_x509_crt_init(&crt);

    /* i thought you could pass the FILE directly to crt_info's *crt
    turns out you need to intialize a struct and use a designated parsing function instead...
    turns out you dont need to use fopen but you just give the path to an mbedtls function ok
    */
    int cert_parse = mbedtls_x509_crt_parse_file(&crt, "root.pem");

    if (cert_parse < 0) {
        char error[1024] = "";
        mbedtls_strerror(cert_parse, error, sizeof(error));
        fprintf(stderr, "Fehler beim Öffnen des Zertifikats: %s\n", error);
        return 1;
    }

    char cert_buffer[1024];
    int cert_status = mbedtls_x509_crt_info(cert_buffer, sizeof(cert_buffer), "", &crt);
    printf("cert status: %d\n", cert_status);
    
    if (cert_status < 0) {
        char error[1024] = "";
        mbedtls_strerror(cert_status, error, sizeof(error));
        fprintf(stderr, "Fehler beim Anzeigen der Zertifikatsinformationen: %s\n", error);
        return 1;
    }

    printf("Zertifikat-Info:\n%s\n", cert_buffer);

    /* to be reused to multiple connections*/
    mbedtls_ssl_config config;
    mbedtls_ssl_config_init(&config);
    /* TLS client via TCP with standard preset*/
    int defaults_status = 
    mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    printf("defaults status: %d\n", defaults_status);

    if (defaults_status != 0) {
        char error[1024] = "";
        mbedtls_strerror(defaults_status, error, sizeof(error));
        fprintf(stderr, "Fehler beim Einrichten der Verbindungskonfiguration: %s\n", error);
        return 1;
    }

    /* just for this connection*/
    mbedtls_ssl_context context;
    mbedtls_ssl_init(&context);

    mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&config, &crt, NULL);
   
    int ssl_setup_status = mbedtls_ssl_setup(&context, &config);
    printf("ssl setup status: %d\n", ssl_setup_status);

    if (ssl_setup_status != 0) {
        char error[1024] = "";
        mbedtls_strerror(ssl_setup_status, error, sizeof(error));
        fprintf(stderr, "Fehler beim SSL-Setup: %s\n", error);
        return 1;
    }

    int hostname_status = mbedtls_ssl_set_hostname(&context, "example.com");
    printf("hostname status: %d\n", hostname_status);

    if (hostname_status != 0) {
        char error[1024] = "";
        mbedtls_strerror(hostname_status, error, sizeof(error));
        fprintf(stderr, "Fehler beim Setzen des Hostnames: %s\n", error);
        return 1;
    }


    /* how is anyone supposed to memorize the order of all these functions*/
    /* why cant i put them all in a try/catch .... i am thankful of any void function*/
    /* how can i make all the error handling clauses less repetitive? do later*/
    /* i may move the error buffer definition outside the rror clause and maybe replace the fprintf with something generic so i can put it in one handler function alongside strerror*/


    /* i copied this code over from the pure HTTP client */
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd == -1) {
        fprintf(stderr, "Fehler: Erstellung des Sockets fehlgeschlagen\n");
        perror("socket");
        return 1;
    }

    /* i didn't want to put the DNS in for now, so this is just a hardcoded cloudflare address from dig example.com*/
    int r = connect(fd, (*res).ai_addr, (*res).ai_addrlen);
    
    if (r == -1) {
        fprintf(stderr, "Fehler: TCP-Verbindung fehlgeschlagen\n");
        perror("connect");
        close(fd);
        freeaddrinfo(res);
        return 1;
    }

    printf("verbindung erfolgreich!\n");

    /* i didnt know you needed to name your own callbacks differently than the types defined for them, i literally took hours to find out*/
    mbedtls_ssl_set_bio(&context, &fd, my_send, my_recv, NULL);
    int handshake_status = mbedtls_ssl_handshake(&context);

    if (handshake_status != 0) {
        char error[1024] = "";
        mbedtls_strerror(handshake_status, error, sizeof(error));
        fprintf(stderr, "Fehler beim TLS-Handshake: %s\n", error);
        return 1;
    }

    printf("TLS-Version: %s\n", mbedtls_ssl_get_version(&context));
    printf("Cipher Suite: %s\n", mbedtls_ssl_get_ciphersuite(&context));

    mbedtls_x509_crt_free(&crt);

    return 0;
}
