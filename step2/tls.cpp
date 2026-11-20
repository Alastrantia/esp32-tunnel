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

    printf("Zertifikat-Info:\n%s", cert_buffer);
    mbedtls_x509_crt_free(&crt);


    return 0;
}
