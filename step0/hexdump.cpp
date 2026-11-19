#include <cstdio>
#include <cstdint>
#include <stdlib.h>

/* DRY version, since character check happens in two places */
/* prints dots for non-ASCII bytes */
char show_character(uint8_t data) {
    if (data >= 32 && data <= 126) {
       return data;
    } else {
        return '.';
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Benutzung: ./hexdump <datei>\n");
        return 1;
    }

    FILE *f = fopen(argv[1], "rb");

    if (f == 0) {
        printf("Fehler: Datei konnte nicht geöffnet werden\n");
        return 1;
    }


    int16_t b;
    uint64_t byte_counter = 0;
    uint8_t pack[16];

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
        
        /* print the 16-byte packs as characters at the end of each line*/
        if (byte_counter % 16 == 15) {
            printf(" ");
            for (int i = 0; i < 16; i++) {
                printf("%c", show_character(pack[i]));
            }
        }

        byte_counter++;
    }

    /* is there a last line that isn't exactly 16 bytes? */
    if (byte_counter % 16 != 0) {
        int puffer_length = byte_counter % 16;
        int missing_bytes = 16 - puffer_length;
        
        /* 
        pads up with whitespace first to make sure it's all aligned in the terminal 
        for every missing byte, print three whitespaces
        plus one extra as a separator between the text and hex bytes that would also be printed on fully packed rows
        */
        printf(" ");
        for (int i = 0; i < missing_bytes; i++) {
            printf("   ");
        }

        for (int i = 0; i < puffer_length; i++) {
            printf("%c", show_character(pack[i]));
        }

    }

    /* Don't print the end line if nothing was ever outputted */
    if (byte_counter != 0) {
        printf("\n");
    }
    

    fclose(f);
    
    return 0;
}