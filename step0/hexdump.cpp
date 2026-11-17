#include <cstdio>
#include <cstdint>

int main() {
    const char text[] = "Größe";
    printf("Größe: %zu\n\n", sizeof(text));

    for (int i = 0; i < (sizeof(text)); i++) {
        uint8_t b = text[i];

        printf("Buchstabe: %c\n in Dezimal: %d\n  in Hex: 0x%02x\n", b, b, b); 
        /* wie hätte man diese dreifachübergabe an die funktion verhindern können? */

        /* 
        printf("Buchstabe: %c\n", text[i]);
        printf("in Hex: 0x%02x\n", text[i]);
        printf("in Dezimal: %d\n", text[i]);*/
    }
    return 0;
}