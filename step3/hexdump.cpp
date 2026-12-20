#include "hexdump.h"
#include <cstdio>
#include <cstdint>

static char show_character(uint8_t data) {
    if (data >= 32 && data <= 126) {
       return data;
    } else {
        return '.';
    }
}

static void print_tab(int indent) {
    for (int tab = 0; tab < indent; tab++) {
        printf("    ");
    }
}

void hexdump(unsigned char *buf, uint64_t len, uint8_t indent) {
    print_tab(indent);
    int b = 0;
    uint64_t byte_counter = 0;
    uint8_t pack[16];

    while (byte_counter != len) {
        b = buf[byte_counter];
        pack[(byte_counter % 16)] = b;

        /* Prints the location in the data for every pack of 16 bytes and makes a new line for the new pack if it isn't the first one */
        if ((byte_counter % 16) == 0) {
            if (byte_counter != 0) {
                printf("\n");
                print_tab(indent);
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
}