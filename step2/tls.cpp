#include <psa/crypto.h>
#include <cstdio>
#include <cstring>
#include <stdint.h>
#include <mbedtls/ssl.h>
#include <mbedtls/error.h>

/*
Command to compile script on my computer:
clang++ -Wall -Wextra -std=c++17 -o tls tls.cpp -I /opt/homebrew/opt/mbedtls/include/ -L /opt/homebrew/opt/mbedtls/lib/ -ltfpsacrypto -lmbedtls -lmbedx509 && ./tls

How can i fix VS Code underlining the #include because it can't find the header files?
it says i should change inlcudePath but where? ill figure it out later

my file wasnt compiling because this COMMENT contained the comment start symbols -_-
*/

int main() {
    int crypto_status = psa_crypto_init();

    if (crypto_status == -1) {
        fprintf(stderr, "Fehler: PSA-Crypto konnte nicht initialisiert werden\n");
        perror("psa_crypto_init");
    }

    printf("PSA bereit: %d\n", crypto_status);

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


    mbedtls_x509_crt_free(&crt);

    /* how is anyone supposed to memorize the order of all these functions*/
    /* why cant i put them all in a try/catch .... i am thankful of any void function*/
    /* how can i make all the error handling clauses less repetitive? do later*/
    /* i may move the error buffer definition outside the rror clause and maybe replace the fprintf with something generic so i can put it in one handler function alongside strerror*/

    return 0;
}
