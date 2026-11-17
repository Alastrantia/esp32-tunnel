#include <cstdio>
#include <cstdint>
#include <stdlib.h>

int main() {
    FILE *f = fopen("test.txt", "rb");

    if (f == 0) {
        printf("Fehler: Datei konnte nicht geöffnet werden\n");
        return 1;

    } else {

        printf("geöffnet\n\n");
        
        int16_t b;
        
        while ((b = fgetc(f)) != EOF) {
            printf("Buchstabe: %c\n in Dezimal: %d\n  in Hex: 0x%02x\n", b, b, b);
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