#include <cstdio>
#include <cstdint>
#include <stdlib.h>

int main() {
    FILE *f = fopen("test.txt", "rb");

    if (f == 0) {
        printf("Fehler: Datei konnte nicht geöffnet werden\n");
        return 1;

    } else {

        
        int16_t b;
        uint64_t byte_counter = 0;
        char pack[16];
    
        while ((b = fgetc(f)) != EOF) {
            pack[(byte_counter % 16)] = b;

            /* Prints the location in the file for every pack of 16 bytes and makes a new line for the new pack if it isn't the first one */
            if ((byte_counter % 16) == 0) {
                if (byte_counter != 0) {
                    printf("\n");
                }
                printf("%08llx: ", byte_counter);
            }
            printf("%02x ", b);
            

            if (byte_counter % 16 == 15) {
                printf(" ");
                for (int i = 0; i < 16; i++) {
                    printf("%c", pack[i]);
                }
            }

            byte_counter++;
        }

        /* Don't print the end line if nothing was ever outputted */
        if (byte_counter != 0) {
            printf("\n");
        }
    }

    fclose(f);
    /*
    char text[] = "Hi";

    for (int i = 0; i < (sizeof(text)); i++) {
        uint8_t b = text[i];

        printf("Buchstabe: %c\n in Dezimal: %d\n  in Hex: 0x%02x\n", b, b, b); 
        
        printf("Buchstabe: %c\n", text[i]);
        printf("in Hex: 0x%02x\n", text[i]);
        printf("in Dezimal: %d\n", text[i]);
    }*/

    return 0;
}