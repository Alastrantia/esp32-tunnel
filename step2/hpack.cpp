#include "hpack.h"
#include "static_table.h"
#include "huffman_table.h"
#include <cstring>

/* read integer/length from puffer as described in RFC 7541 section 5.1*/
int read_prefix_integer(unsigned char *buf, size_t len, int *integer, int prefix_size, size_t *used_bytes) {
    int maximum_int = (1 << prefix_size) - 1;
    unsigned char current_byte = 0;
    int i = 0;

    if (len == 0) {
        fprintf(stderr, "Kein Byte zu lesen verfügbar, da len = 0\n");
        return 1;
    }

    if (prefix_size > 8 || prefix_size < 1) {
        fprintf(stderr, "Präfix zu groß/klein\n");
        return 1;
    }

    /* if integer fits in prefix, just return it*/
    current_byte = buf[i] & maximum_int; /* 2n-1 acts as a mask to isolate the value and the prefix */
    if (current_byte < maximum_int) {
        *used_bytes = 1;
        *integer = (int) current_byte;
        return 0;
    }

    /* if not, set it to the maximum integer possible for that prefix size and continue with the next byte*/
    *integer = maximum_int;
    bool is_there_next_byte = true;
    /* prevent shifting by over 32 bits/int overflows!!!*/
    uint8_t max_follow_up_bytes = 4;

    while (is_there_next_byte) {
        i++;
        if ((size_t) i >= len) {
            fprintf(stderr, "prefix integer nicht vollständig in buffer enthalten\n");
            return 1;
        }

        if (i > max_follow_up_bytes) {
            fprintf(stderr, "zu viele follow-up bytes bei der dekodierung eines prefix integers\n");
            return 1;
        }

        current_byte = buf[i];
        is_there_next_byte = current_byte & 0b10000000; /* isolate the first bit that determines whether there is a next one */
        *integer += (current_byte & 0b01111111) * (1 << ((i - 1) * 7));
        /* add the actual payload parts of the byte without the leftmost bit to the total value*/
    }

    *used_bytes = i + 1;
    return 0;
}

/* i am fearing this*/
int decode_huffman(unsigned char *in_buf, size_t len, unsigned char *out_buf, size_t out_buf_capacity, size_t *written_bytes) {
    size_t byte_counter = 0;
    unsigned char current_byte = 0;
    uint32_t current_buffer = 0;
    uint8_t bit_counter = 0;
    int written_character_counter = 0;

    /* idea: i resets and stupidly iterates over every byte, while bit_counter and buffer carry over up to 30 bits*/

    while (byte_counter < len) {
        current_byte = in_buf[byte_counter];
        /* extract bits from byte starting at MSB*/
        for (int i = 7; i >= 0; i--) {
            
            bool bit = (current_byte >> i) & 0x01;
            /* shift left by one, then add new bit at the very left with bitwise OR*/
            current_buffer = current_buffer << 1;
            current_buffer |= bit;
            bit_counter++;

            /* printf("%d", bit); */

            for (int code = 0; code < 257; code++) {
                Huffman_Code current_code = huffman_table[code];

                /* add char to output buffer if huffman code AND length matches*/
                if (current_code.code == current_buffer && current_code.code_length == bit_counter) {
                    if (code == 256) {
                        fprintf(stderr, "EOS-Zeichen im String enthalten: huffman dekodierung abgebrochen\n");
                        return 1;
                    }

                    if (out_buf_capacity <= (size_t) written_character_counter) {
                        fprintf(stderr, "fehler beim dekodieren eines huffman-strings: nicht genügend platz im output-buffer");
                        return 1;
                    }

                    *(out_buf + written_character_counter) = code;
                    /* printf("\ncharacter gefunden: %c\n", code); */
                    written_character_counter++;
                    
                    /* reset buffer + counter for next character*/
                    /* i accidentally reset i to 0 here, jumping to the next byte, which broke it*/
                    bit_counter = 0;
                    current_buffer = 0;
                    break;
                }
            }
        }
        byte_counter++;
    }
    
    printf("\n");
    *written_bytes = written_character_counter;
    /* printf("übrige bits: %d\n", bit_counter); */
    
    if (bit_counter > 7) {
        fprintf(stderr, "zu viele übriggebliebene bits: huffman-dekodierung fehlgeschlagen!\n");
        return 1;
    }

    /* make sure all remaining bits are set to one*/
    if (((1 << bit_counter) - 1) != current_buffer) {
        fprintf(stderr, "fehler bei huffman-decoding: nicht alle übrigen bits sind 1\n");
        return 1;
    }

    return 0;
}

int read_string_literal(
        unsigned char *in_buf, 
        size_t buf_len, 
        bool *huffman_used, 
        size_t *string_length, 
        size_t *used_bytes, 
        unsigned char* out_buf, 
        size_t out_buf_capacity
    ) {

    size_t length_used_bytes = 0;
    int prefix_integer = 0;

    /* decode string length from 7-bit prefix integer, with total buffer length as limit*/
    int status = read_prefix_integer(&(in_buf[0]), buf_len, &prefix_integer, 7, &length_used_bytes);

    if (status != 0) {
        fprintf(stderr, "fehler beim dekodieren eines string-literals: längen-integer konnte nicht gelesen werden");
        return 1;
    }

    /* first bit in first byte determines whether huffman coding is used*/
    *huffman_used = in_buf[0] & 0b10000000;
    *string_length = (int) prefix_integer;
    *used_bytes = length_used_bytes + *string_length;

    if (*used_bytes > buf_len) {
        fprintf(stderr, "string literal nicht vollständig in puffer enthalten: bräuchte %zu bytes, hat nur %zu\n", *used_bytes, buf_len);
        return 1;
    }

    /* printf("string literal dekodiert:\n"
    "huffman_bit: %d\n"
    "string-länge: %zu\n"
    "insgesamter byte-verbrauch: %zu\n\n", *huffman_used, *string_length, *used_bytes); */

    unsigned char *string_start = &in_buf[length_used_bytes];

    if (*huffman_used) {
        size_t written_bytes = 0;
        int status = decode_huffman(string_start, *string_length, out_buf, out_buf_capacity - 1, &written_bytes);
        *string_length = written_bytes;
        // add nullterminator
        out_buf[*string_length] = 0x00;
        return status;
    }

    if (*string_length + 1 > out_buf_capacity) {
        fprintf(stderr, "nicht genug platz im output buffer");
        return 1;
    }

    /* if no huffman coding is used, simply copy string part of the array to the output buffer*/
    memcpy(out_buf, string_start, *string_length);
    // add nullterminator
    out_buf[*string_length] = 0x00;

    return 0;
}

uint8_t read_header_prefix(uint8_t first_byte, uint8_t *type) {
    // first byte is shifted so only the leftmost 4 bits are kept
    *type = first_byte >> 4;

    if (*type & INDEXED_HEADER_FIELD) {*type = INDEXED_HEADER_FIELD; return 7;}
    if (*type & LITERAL_HEADER_FIELD_INDEX) {*type = LITERAL_HEADER_FIELD_INDEX; return 6;}
    if (*type & DYNAMIC_TABLE_SIZE_UPDATE) {*type = DYNAMIC_TABLE_SIZE_UPDATE; return 5;}
    if (*type & LITERAL_HEADER_FIELD_NEVER_INDEX) {*type = LITERAL_HEADER_FIELD_NEVER_INDEX; return 4;}
    if (*type == LITERAL_HEADER_FIELD_NO_INDEX) {*type = LITERAL_HEADER_FIELD_NO_INDEX; return 4;}
    
    return 1;
}

// throw out old entries until table->used_bytes is below target size
int make_table_smaller(Table_Info *table, size_t target_size) {
    while (table->used_bytes > target_size) {
        // printf("%zu + %zu > %zu\n", table->used_bytes, new_entry_size, table->max_size);
        const char* oldest_entry_name = (const char *) table->entries[61 + table->used_entries].name;
        const char* oldest_entry_value = (const char *) table->entries[61 + table->used_entries].value;

        size_t oldest_entry_size = strlen(oldest_entry_name) + strlen(oldest_entry_value) + 32;
        // printf("oldest entry: %s: %s, %zu\n", oldest_entry_name, oldest_entry_value, oldest_entry_size);
        
        // replace the entry with an empty struct
        table->entries[61 + table->used_entries] = {};
        table->used_bytes -= oldest_entry_size;
        table->used_entries--;

        // printf("eintrag %zu entfernt! %zu bytes freigeworden! neue tabellengröße %zu\n", 61 + table->used_entries, oldest_entry_size, table->used_bytes);
    }
    return 0;
}


// inserts new table_entry at index 62 and moves all existing entries down
int add_dynamic_table_entry(Table_Info *table, const char *name, const char *value) {
    // IMPORTANT: move copying to the local header UP!!!!!
    /* if field name comes from the table and value is new, old field name may be DISCARDED and rest be SHIFTED
      before new VALUE is inserted, may result in WRONG header-name and header-value pairs!
    */
    // if i had read the RFC 4.4 section more carefully i would have known!
    Dynamic_Table_Entry header;
    size_t field_1_len = strlen(name);
    size_t field_2_len = strlen(value);

    if (field_1_len >= sizeof(header.name) || field_2_len >= sizeof(header.value)) {
        fprintf(stderr, "fehler: header-felder passen nicht in puffer der dynamischen tabelle");
        return 1;
    }

    // only copy actual length of header values + nullterminator instead of 256
    memcpy(&header.name, name, field_1_len + 1);
    memcpy(&header.value, value, field_2_len + 1);

    size_t new_entry_size = field_1_len + field_2_len + 32;
    // printf("größe des neuen eintrags: %zu\n", new_entry_size);

    // empty the table if the size of the entry to be added exceeds the entire table size
    if (new_entry_size > table->max_size) {
        table->used_entries = 0;
        table->used_bytes = 0;
        return 0;
    }

    // if the new entry would make the table exceed its maximum size, the oldest element is deleted until there is enough space again
    make_table_smaller(table, table->max_size - new_entry_size);    

    // first index is dropped
    for (int i = 62 + table->used_entries; i > 62; i--) {
        table->entries[i] = table->entries[i - 1];
    }
    
    table->entries[62] = header;
    table->used_entries += 1;
    table->used_bytes += new_entry_size;

    return 0;
}


// luckily this uglyness will only ever be used here! huh huh!
static int read_header_field(unsigned char *buf, size_t leftover_bytes, Table_Entry *header, size_t *current_header_used_bytes, unsigned char *name_buf, unsigned char *value_buf, size_t name_buf_capacity, size_t value_buf_capacity, Table_Info *dynamic_table, uint8_t *representation_type) {
    uint8_t prefix_int_size = read_header_prefix(buf[0], representation_type);

    // count total bytes used for this header representation
    *current_header_used_bytes = 0;
    
    // begin by reading prefix integer of the right size for every representation type
    int prefix_integer;
    size_t prefix_used_bytes;
    int integer_status= read_prefix_integer(&(buf[0]), leftover_bytes, &prefix_integer, prefix_int_size, &prefix_used_bytes);
    if (integer_status == 1) return 1;

    *current_header_used_bytes += prefix_used_bytes;

    if (*representation_type == INDEXED_HEADER_FIELD && prefix_integer == 0) {
        fprintf(stderr, "fehler beim lesen des header-blocks: indexed header field representation index kann nicht 0 sein!");
        return 1;
    }

    if (*representation_type == DYNAMIC_TABLE_SIZE_UPDATE) {
        if ((size_t) prefix_integer > dynamic_table->max_rfc_size) {
            fprintf(stderr, "größe der dynamischen tabelle konnte nicht geändert werden: größer als %zu bytes", dynamic_table->max_rfc_size);
            return 1;
        }

        dynamic_table->max_size = (size_t) prefix_integer;
        make_table_smaller(dynamic_table, dynamic_table->max_size);
        printf("neue maximale größe der dynamischen tabelle: %d", prefix_integer);
        // custom status so main block function knows it shouldnt print a decoded header
        return 2;
    }

    if (prefix_integer > 0 && prefix_integer < 62) {
        *header = static_table[prefix_integer - 1];
    }

    if (prefix_integer > 61) {
        if ((size_t) prefix_integer > 61 + dynamic_table->used_entries) {
            fprintf(stderr, "index für INDEXED_HEADER_FIELD größer als höchster eintrag in dynamic table: abruf nicht möglich\n");
            return 1;
        }

        // remove local variable entry: pointers in header would still point to local variable that is gone after function call
        header->name = (const char *) dynamic_table->entries[prefix_integer].name;
        header->value = (const char *) dynamic_table->entries[prefix_integer].value;
    }

    if (*representation_type == INDEXED_HEADER_FIELD) return 0;
    // types existing beyond this point: all of them have a string to read


    /* unused function outputs, MAYBE: add compatibility for nullptrs in function to avoid this*/
    bool huffman_used;
    size_t string_length;
    size_t string_used_bytes;

    int literal_1_status = read_string_literal(&(buf[*current_header_used_bytes]), leftover_bytes - *current_header_used_bytes, &huffman_used, &string_length, &string_used_bytes, name_buf, name_buf_capacity);
    if (literal_1_status == 1) return 1;

    *current_header_used_bytes += string_used_bytes;

    // if the prefix int is an index from the dynamic table: string is header value
    if (prefix_integer != 0) {
        header->value = (const char *) name_buf;
        return 0;
    }

    // if it isn't, there's a second string for the value
    header->name = (const char *) name_buf;

    bool value_huffman_used;
    size_t value_string_length;
    size_t value_string_used_bytes;

    int literal_2_status = read_string_literal(&(buf[*current_header_used_bytes]), leftover_bytes - *current_header_used_bytes, &value_huffman_used, &value_string_length, &value_string_used_bytes, value_buf, value_buf_capacity);
    *current_header_used_bytes += value_string_used_bytes;
    if (literal_2_status == 1) return 1;

    header->value = (const char *) value_buf;

    return 0;
}

/* read HPACK-encoded header block */
int read_header_block(unsigned char *buf, size_t len, Table_Info *dynamic_table) {
    size_t current_header_used_bytes = 0;
    Table_Entry header;
    unsigned char name_buf[256];
    unsigned char value_buf[256];

    for (size_t i = 0; i < len; i += current_header_used_bytes) {
        if ((size_t) i >= len) {
            fprintf(stderr, "bytes passen nicht alle in den puffer!");
            return 1;
        }

        uint8_t representation_type;
        int status = read_header_field(&(buf[i]), len - i, &header, &current_header_used_bytes, name_buf, value_buf, sizeof(name_buf), sizeof(value_buf), dynamic_table, &representation_type);
        if (status == 1) return 1;

        if (status == 0) {
            printf("Dekodierter Header: %s: %s\n", header.name, header.value);
        }

        // add new entries to dynamic table for literal header fields with incremental indexing
        if (representation_type == LITERAL_HEADER_FIELD_INDEX) {
            int dynamic_status = add_dynamic_table_entry(dynamic_table, header.name, header.value);
            if (dynamic_status != 0) return 1;

            printf("neuer eintrag in der dynamischen tabelle angelegt\n");
        }
    }
    return 0;
}