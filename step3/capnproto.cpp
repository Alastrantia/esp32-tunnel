#include <cstdint>
#include <cstdio>


//adoption of the function in h2.cpp for little-endian
//turns an array of bytes and the amount of them into an integer
uint64_t combine_bytes(unsigned char *buf, size_t len) {
    /* buf[0] is the least significant byte*/

    if (len > 8) {
        fprintf(stderr, "Bytes können nicht kombiniert werden, keine >64-Bit verschiebung möglich\n");
        return 1;
    }

    uint64_t total_value = 0;
    // loop from left byte to right
    for(size_t i = 0; i < len; i++) {
        unsigned char current_byte = buf[i];
        // printf("aktuelles byte in dezimal: %d, in hex: %0x \n", current_byte, current_byte);

        // current byte is shifted left by i * 8, this took me a while to figure out......
        total_value |= (uint64_t) current_byte << (i * 8);
    }

    printf("Bytes kombiniert: %llu, 0x%08llx\n", total_value, total_value);
    return total_value;
}

#define STRUCT_POINTER 0
#define LIST_POINTER 1


int read_pointer(unsigned char *buf, size_t len) {
    /*
    capnproto pointer definition things:
    - rightmost 2 bits: type, 0 = struct pointer, 1 = list pointer
    - rest of byte0-byte3: offset in WORDS (8 bytes per word), signed

    if struct pointer:
    - byte4-5: size in WORDS
    - byteSIX-SEVENNNNNNN: amount of pointers

    if list pointer:
    - byte 4, 3 rightmost bits: **CODE** for element size
    - rest of byte4-byte7: amount of elements

    root pointer comes after segment table; segment table:
    - 4 bytes for the size of the table - 1
    - 4 bytes for every segment: size of that segment
    - padding so entire segment block sits at word border

    */

    uint64_t pointer_value = combine_bytes(buf, len);
    // just the two rightmost bits
    uint8_t pointer_type = pointer_value & 0b11;
    printf("pointer-typ: %d\n", pointer_type);

    // masks just the remains of the first byte till byte 3
    int offset = (pointer_value & 0xfffffffc) >> 2;
    printf("offset: %d\n", offset);
    
    if (pointer_type == STRUCT_POINTER) {
        // bytes 4-5
        int size = (pointer_value & 0xffff00000000) >> 32; 
        // bytes 6-7
        uint16_t pointer_amount = (pointer_value & 0xffff000000000000) >> 48; 

        printf("größe des struct-pointers: %d words, %d pointer\n", size, pointer_amount);

    }

    if (pointer_type == LIST_POINTER) {
        // 3 rightmost bits of byte 4
        int size = (pointer_value & 0x0700000000) >> 32;

        // rest of byte 4-byte 7
        uint32_t element_count = (pointer_value & 0xfffffff800000000) >> 35;
        
        printf("größe des listen-pointers: code — %d , %d elementanzahl\n", size, element_count);
    }

    // maybe i should have FUCKING SHIFTED IT BEFORE APPLYING THE BITMASKS

    return 1;
}

int read_segment_table(unsigned char *buf, size_t len, size_t *used_bytes, uint64_t *segment_sizes_buf, size_t segment_sizes_buf_len) {
    if (len < 4) {
        fprintf(stderr, "Segment-Tabelle kann nicht gelesen werden: Buffer muss mindestens 4 Bytes groß sein\n");
        return 1;
    }

    // there is always at least one segment in a messsage, even if the bytes add up to 0
    int segment_count = combine_bytes(buf, 4) + 1;
    printf("%d Segment(e) gefunden!\n", segment_count);

    for (int i = 0; i < segment_count; i++) {
        int list_index = (i + 1) * 4;

        uint64_t current_segment_size = combine_bytes(&buf[list_index], list_index + 4);
        printf("Größe von Segment %d: %llu Words\n", i + 1, current_segment_size);

        if (i + 1 < (int) segment_sizes_buf_len) {
            segment_sizes_buf[i] =  current_segment_size;
        }
    }

    *used_bytes = 4 + (segment_count * 4);
    printf("Verwendete bytes bei der Segment-Tabelle: %zu\n", *used_bytes);

    // if there's an uneven number of segments and used_bytes is not at a word boundary, 4 bytes of padding are added
    if (segment_count % 2 == 0) *used_bytes += 4;

    return 0;
}

int decode_message(unsigned char *buf, size_t len) {
    // the first few bytes of the message are read for the segment table
    size_t segment_table_used_bytes = 0;
    uint64_t segment_sizes_buf[256] = {};

    read_segment_table(buf, len, &segment_table_used_bytes, segment_sizes_buf, sizeof(segment_sizes_buf));
    printf("\n\n");
    printf("beginn des root-pointers: byte %d\n", segment_table_used_bytes);
     printf("länge des root-pointers: IMMER 8 bytes/1 word\n\n");

    // the root pointer of the first segment is read
    read_pointer(&buf[segment_table_used_bytes], 8);


    return 0;
}

int main() {
    unsigned char bytes[] = {0x05, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00};
    combine_bytes(bytes, sizeof(bytes));

    unsigned char struct_pointer[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00};
    read_pointer(struct_pointer, sizeof(struct_pointer));
    printf("\n\n");

    unsigned char list_pointer[] = {0x05, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00};
    read_pointer(list_pointer, sizeof(list_pointer));
    printf("\n\n");

    /* this should decode a segment table with one element, the root pointer, a struct pointer and a list pointer*/
    unsigned char test_message[] = {0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00,
                                    0x05, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00,
                                    0x61, 0x62, 0x63, 0x00, 0x00, 0x00, 0x00, 0x00, 0xde, 0xad, 0xbe, 0xef, 0x00, 0x00, 0x00, 0x00};


    decode_message(test_message, sizeof(test_message));
}