#include <psa/crypto.h>
#include <cstdio>
#include <cstring>
#include <stdint.h>

/*
Command to compile script on my computer:
clang++ -Wall -Wextra -o tls tls.cpp -I /opt/homebrew/opt/mbedtls/include/ -L /opt/homebrew/opt/mbedtls/lib/ -ltfpsacrypto && ./tls

How can i fix VS Code underlining the #include because it can't find the header files?
it says i should change inlcudePath but where? ill figure it out later
*/

int main() {
    int crypto_status = psa_crypto_init();

    if (crypto_status == -1) {
        fprintf(stderr, "Fehler: PSA-Crypto konnte nicht initialisiert werden\n");
        perror("psa_crypto_init");
    }

    printf("PSA bereit: %d\n", );

    return 0;
}
