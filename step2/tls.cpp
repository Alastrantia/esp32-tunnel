#include <psa/crypto.h>
#include <cstdio>
#include <netdb.h>
#include <arpa/inet.h>
#include <mbedtls/ssl.h>
#include <mbedtls/error.h>
#include <unistd.h>
#include <cstring>
/* not using mbedTLS networking stack, had to add this for error constants*/
#include <mbedtls/net_sockets.h>
#include "huffman_table.h"
#include "static_table.h"

/*
Command to compile script on my computer:
clang++ -Wall -Wextra -std=c++17 -o tls tls.cpp -I /opt/homebrew/opt/mbedtls/include/ -L /opt/homebrew/opt/mbedtls/lib/ -ltfpsacrypto -lmbedtls -lmbedx509 -fsanitize=undefined && ./tls
*/

#define HOSTNAME "example.com"
#define PORT "443"
#define CERT_FILE_PATH "root.pem"
#define MAX_DYNAMIC_TABLE_SIZE 4096 // bytes as defined in the RFC

int my_send(void *ctx, const unsigned char *buf, size_t len) {
    /* at least i learned that you cant just dereference void* pointers, so you need to cast it as a type-pointer and then dereference that!*/
    int fd = *((int *)ctx);

    /*ok i googled and i was gonna make a struct with my request data and pass a pointer to that but i just need to be a dumb pipe and send *buf*/
    ssize_t status = send(fd, (const char *) buf, len, 0);

    if (status == -1) {
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }
    return (int) status;
}

uint64_t combine_bytes(unsigned char *buf, size_t len) {
    /* this turns an array of bytes and the amount of them into an integer, assuming big endian*/
    /* buf[0] is the most significant byte*/

    if (len > 8) {
        printf("Bytes können nicht kombiniert werden, keine >64-Bit verschiebung möglich");
        return 1;
    }

    uint64_t total_value = 0;
    for (int i = len; i > 0; i--) {
        unsigned char current_byte = buf[len - i];
        /* printf("aktuelles byte in dezimal: %d, in hex: %0x \n", current_byte, current_byte); */
        total_value |= ((uint64_t)current_byte << (8 * (i - 1)));
    }

    /* printf("Bytes kombiniert: %llu, 0x%08llx\n", total_value, total_value); */
    return total_value;
}

/* returns combined bytes in a range anywhere in a given array*/
uint64_t byte_range(unsigned char *buf, uint64_t start_pos, uint64_t end_pos) {
    int interval_size = end_pos - start_pos;

    return combine_bytes(&(buf[start_pos]), interval_size);
}

/* returns the 8-bit HTTP/2 frame type as text*/
const char* type_str(uint8_t type_int) {
    if (type_int > 9) {
        return "Unknown Frame Type";
    }

    const char* all_types[] = {"DATA", "HEADERS", "PRIORITY", "RST_STREAM", "SETTINGS", "PUSH_PROMISE", "PING", "GOAWAY", "WINDOW_UPDATE", "CONTINUATION"};
    return all_types[type_int];
}

/* returns request_content to be used at the start of a connection */
int http2_start(unsigned char* request_content, size_t *len) {
    /* 9 bytes, length 0, no payload, type = settings*/
    const char connection_preface[] = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";
    const char settings_frame[] = {0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00};
    *len = (size_t) strlen(connection_preface) + sizeof(settings_frame);

    /* so this block should be exactly 24 + 9 bytes long, but the the connection preface as a char array has a null terminator right?*/

    
    memcpy(request_content, connection_preface, strlen(connection_preface));
    memcpy(request_content + strlen(connection_preface), settings_frame, sizeof(settings_frame));

    return 0;
}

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

/* definitions for header field representations*/
#define INDEXED_HEADER_FIELD 0b1000
#define LITERAL_HEADER_FIELD_INDEX 0b0100
#define LITERAL_HEADER_FIELD_NO_INDEX 0b0000
#define LITERAL_HEADER_FIELD_NEVER_INDEX 0b0001
#define DYNAMIC_TABLE_SIZE_UPDATE 0b0010

// time to start segmenting everything into mini functions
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

struct Dynamic_Table_Entry {
    unsigned char name[256];
    unsigned char value[256];
};

// i am tired of passing down hundreds of parameters so i will start doing THIS
struct Table_Info {
    Dynamic_Table_Entry entries[4096];
    size_t used_entries;
    size_t used_bytes; // 256 + 256 + 32 bytes per entry at current sizes
    size_t max_size; // also in BYTES, not entries, this is the VARIABLE one that can be changed at runtime!
    size_t max_rfc_size; // maximum size as defined in the RFC! 4096 BYTES!
};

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

int read_header_field(unsigned char *buf, size_t leftover_bytes, Table_Entry *header, size_t *current_header_used_bytes, unsigned char *name_buf, unsigned char *value_buf, size_t name_buf_capacity, size_t value_buf_capacity, Table_Info *dynamic_table, uint8_t *representation_type) {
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

/* creates a blank settings frame with the ACK flag set*/
int ack_settings(unsigned char *ack_frame) {
    char frame[] = {0x00, 0x00, 0x00, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00};
    for (int i = 0; i < 9; i++) {
        *(ack_frame + i) = frame[i];
    }
     
    return 0;
}

/* creates a headers frame for example.com */
int example_com_headers(unsigned char *headers_frame, size_t *len) {
    /* hardcoded block with these pseudo-headers from the static table:
    - :method: GET
    - :path: /
    - :scheme: https

    additionally, :authority is sent with the non-huffman encoded value "example.com", not altering the peer's dynamic table
    */
    
    const unsigned char payload[] = {0x82, 0x87, 0x84, 0x01, 0x0B, 0x65, 0x78, 0x61, 0x6d, 0x70, 0x6c, 0x65, 0x2e, 0x63, 0x6f, 0x6d};
    size_t length = sizeof(payload);
    /* set END_HEADERS + END_STREAM flags*/
    const char flags = 0b00000101;
    const char stream_id = 1;
    /* this only works if the length is short enough for a char and fits in just the third length byte, both of which is true*/
    const char frame[] = {0x00, 0x00, (char) length, 0x01, flags, 0x00, 0x00, 0x00, stream_id};

    *len = (size_t) sizeof(frame) + sizeof(payload);
    
    
    memcpy(headers_frame, frame, sizeof(frame));
    memcpy(headers_frame + sizeof(frame), payload, sizeof(payload));
     
    return 0;
}

int parse_http_frames(unsigned char *buf, size_t len, bool *is_settings, Table_Info *dynamic_table) {
    
    uint64_t i = 0;
    int frame_counter = 0;
    while (i < (uint64_t) len) {
        if (len - i < 9) {
            printf("Header nicht lesbar: 9 Bytes nötig, nur noch %llu übrig\n", len - i);
            return 1;
        }

        /* 3 bytes for the frame length*/
        uint64_t payload_length = byte_range(buf, i + 0, i + 3);
        printf("Payload-Länge: %llu Octets\n", payload_length);

        if (payload_length > len - (i + 9)) {
            printf("Frame unvollständig: %llu Bytes nötig, nur %llu Bytes vorhanden\n", payload_length, len - (i + 9));
            return 1;
        }

        /* one byte for the frame type*/
        uint8_t type_int = (uint8_t) byte_range(buf, i + 3, i + 4);
        bool ack_flag = byte_range(buf, i + 4, i + 5) & 0x01;

        if (type_int == 4 && !ack_flag) {
            /* needed so the main recv loop can trigger ACK after server sends their settings (that AREN't an ACK)*/
            *is_settings = true;
        }
        const char* str_type = type_str(type_int);
        printf("Frame-Typ: %s\n", str_type);

        /* another byte for the flags*/
        uint8_t flags = (uint8_t) byte_range(buf, i + 4, i + 5);
        printf("Flags als Hex: %08x\n", flags);


        uint64_t stream_id = byte_range(buf, i + 5, i + 9);
        /* this contains both the reserved bit and the 31 bit unsigned integer, so i need to kick the leftmost bit away*/

        uint64_t mask = 0x7fffffff; 
        stream_id = stream_id & mask;
        printf("Stream-ID: %llu\n", stream_id);

        // parse header frames!!!
        if (type_int == 0x01) {
            if (flags & 0x8 || flags & 0x20) {
                fprintf(stderr, "fehler: PADDED- und PRIORITY-flags aktuell nicht unterstützt");
                return 1;
            }
            read_header_block(&(buf[i + 9]), (size_t) payload_length, dynamic_table);
        }
        
        i += (9 + payload_length); /* I FORGOT THE LENGTH IS JUST FOR THE PAYLOAD EXCLUDING THE HEADER THOSE +9 TOOK LONG TO FIGURE OUT*/
        frame_counter++;
        printf("index: %llu", i);
        printf("\n\n");

    }

    printf("%d Frames gefunden\n", frame_counter);
    return 0;

}


int my_recv(void *ctx, unsigned char *buf, size_t len) {
    /* do i need to loop the receiving and keep another second internal buffer here or does mbedTLS do it on the outside of this function? */
    int fd = *((int *) ctx);

    ssize_t status = recv(fd, (char *) buf, len, 0);

    if (status == -1) {
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }
    return (int) status;
    /* should you keep the cast on the buffer even if you need to pass the pointer anyways?*/
}

char show_character(uint8_t data) {
    if (data >= 32 && data <= 126) {
       return data;
    } else {
        return '.';
    }
}

void hexdump(unsigned char *buf, uint64_t len) {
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

int h2_write(unsigned char* request_content, size_t content_length, mbedtls_ssl_context *context) {
    printf("content length: %zu\n", content_length);
    hexdump(request_content, content_length);
    size_t written_bytes = 0;
    ssize_t request = 0;
    
    while (written_bytes < content_length) {
        request = mbedtls_ssl_write(context, &(request_content[written_bytes]), content_length - written_bytes);

        if (request < 0) {
            char error[1024] = "";
            mbedtls_strerror(request, error, sizeof(error));
            fprintf(stderr, "Fehler beim Sender der HTTP-Request: %s\n", error);
            return 1;
        }
        written_bytes += request;
        printf("%zd Bytes geschrieben\n", written_bytes);
    }
    return 0;
}

int test_dynamic_table(Table_Info *dynamic_table) {
    // C3.1 and C3.2 tests for HPACK from the RFC appendix
    unsigned char test_3_1[] = {0x82, 0x86, 0x84, 0x41, 0x0f, 0x77, 0x77, 0x77, 0x2e, 0x65, 0x78, 0x61, 0x6d, 0x70, 0x6c, 0x65, 0x2e, 0x63, 0x6f, 0x6d};
    unsigned char test_3_2[] = {0x82, 0x86, 0x84, 0xbe, 0x58, 0x08, 0x6e, 0x6f, 0x2d, 0x63, 0x61, 0x63, 0x68, 0x65};

    read_header_block(test_3_1, sizeof(test_3_1), dynamic_table);
    read_header_block(test_3_2, sizeof(test_3_2), dynamic_table);

    // C5.1 - 5.3 from RFC
    // expected table size: 222
    unsigned char test_5_1[] = {0x48, 0x03, 0x33, 0x30, 0x32, 0x58, 0x07, 0x70, 0x72, 0x69, 0x76, 0x61, 0x74, 0x65, 0x61, 0x1d,
    0x4d, 0x6f, 0x6e, 0x2c, 0x20, 0x32, 0x31, 0x20, 0x4f, 0x63, 0x74, 0x20, 0x32, 0x30, 0x31, 0x33,
    0x20, 0x32, 0x30, 0x3a, 0x31, 0x33, 0x3a, 0x32, 0x31, 0x20, 0x47, 0x4d, 0x54, 0x6e, 0x17, 0x68,
    0x74, 0x74, 0x70, 0x73, 0x3a, 0x2f, 0x2f, 0x77, 0x77, 0x77, 0x2e, 0x65, 0x78, 0x61, 0x6d, 0x70,
    0x6c, 0x65, 0x2e, 0x63, 0x6f, 0x6d};


    // expected table size: 222 (i wasted so much time thinking something was wrong when the size didnt change....)
    unsigned char test_5_2[] = {0x48, 0x03, 0x33, 0x30, 0x37, 0xc1, 0xc0, 0xbf};

    // test for WARNING in RFC 4.4!!!
    unsigned char test_extra[] = {
        0x7f, 0x02, 0x0a, 0x6d, 0x61, 0x78, 0x2d, 0x61, 0x67, 0x65, 0x3d, 0x36, 0x30, 0xbe
    };

    // expected table size: 215
    unsigned char test_5_3[] = {
        0x88, 0xc1, 0x61, 0x1d, 0x4d, 0x6f, 0x6e, 0x2c, 0x20, 0x32, 0x31, 0x20, 0x4f, 0x63, 0x74, 0x20,
        0x32, 0x30, 0x31, 0x33, 0x20, 0x32, 0x30, 0x3a, 0x31, 0x33, 0x3a, 0x32, 0x32, 0x20, 0x47, 0x4d,
        0x54, 0xc0, 0x5a, 0x04, 0x67, 0x7a, 0x69, 0x70, 0x77, 0x38, 0x66, 0x6f, 0x6f, 0x3d, 0x41, 0x53,
        0x44, 0x4a, 0x4b, 0x48, 0x51, 0x4b, 0x42, 0x5a, 0x58, 0x4f, 0x51, 0x57, 0x45, 0x4f, 0x50, 0x49,
        0x55, 0x41, 0x58, 0x51, 0x57, 0x45, 0x4f, 0x49, 0x55, 0x3b, 0x20, 0x6d, 0x61, 0x78, 0x2d, 0x61,
        0x67, 0x65, 0x3d, 0x33, 0x36, 0x30, 0x30, 0x3b, 0x20, 0x76, 0x65, 0x72, 0x73, 0x69, 0x6f, 0x6e,
        0x3d, 0x31
    };

    
    read_header_block(test_5_1, sizeof(test_5_1), dynamic_table);
    printf("größe der dynamischen tabelle nach C5.1: %zu\n\n", dynamic_table->used_bytes);
    read_header_block(test_5_2, sizeof(test_5_2), dynamic_table);
    printf("größe der dynamischen tabelle nach C5.2: %zu\n\n", dynamic_table->used_bytes);
    read_header_block(test_extra, sizeof(test_extra), dynamic_table);
    printf("größe der dynamischen tabelle nach Extra-Test: %zu\n\n", dynamic_table->used_bytes);
    read_header_block(test_5_3, sizeof(test_5_3), dynamic_table);
    printf("größe der dynamischen tabelle nach C5.3: %zu\n\n", dynamic_table->used_bytes);

    return 0;
}

int main() {
    // define dynamic table to be used for HPACK here, passed down to the header field parser
    Table_Info dynamic_table;
    dynamic_table.used_entries = 0;
    dynamic_table.max_size = 256;
    dynamic_table.used_bytes = 0;
    dynamic_table.max_rfc_size = MAX_DYNAMIC_TABLE_SIZE;

    test_dynamic_table(&dynamic_table);

    psa_status_t crypto_status = psa_crypto_init();

    if (crypto_status != PSA_SUCCESS) {
        fprintf(stderr, "Fehler: PSA-Crypto konnte nicht initialisiert werden. Fehlercode: %d\n", crypto_status);
        return 1;
    }

    printf("PSA bereit: %d\n", crypto_status);

    struct addrinfo hints;

    /* WHY IS MEMSET IN CSTRING?? */
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    
    struct addrinfo *res;
    int err = getaddrinfo(HOSTNAME, PORT, &hints, &res);

    if (err != 0) {
        fprintf(stderr, "%s\n", gai_strerror(err));
        return 1;
    }
    

    mbedtls_x509_crt crt;
    mbedtls_x509_crt_init(&crt);

    /* i thought you could pass the FILE directly to crt_info's *crt
    turns out you need to intialize a struct and use a designated parsing function instead...
    turns out you dont need to use fopen but you just give the path to an mbedtls function ok
    */
    int cert_parse = mbedtls_x509_crt_parse_file(&crt, CERT_FILE_PATH);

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
    const char* protocols[] = {"h2", "http/1.1", NULL};

    mbedtls_ssl_conf_alpn_protocols(&config, protocols);
   
    int ssl_setup_status = mbedtls_ssl_setup(&context, &config);
    printf("ssl setup status: %d\n", ssl_setup_status);

    if (ssl_setup_status != 0) {
        char error[1024] = "";
        mbedtls_strerror(ssl_setup_status, error, sizeof(error));
        fprintf(stderr, "Fehler beim SSL-Setup: %s\n", error);
        return 1;
    }

    int hostname_status = mbedtls_ssl_set_hostname(&context, HOSTNAME);
    printf("hostname status: %d\n", hostname_status);

    if (hostname_status != 0) {
        char error[1024] = "";
        mbedtls_strerror(hostname_status, error, sizeof(error));
        fprintf(stderr, "Fehler beim Setzen des Hostnames: %s\n", error);
        return 1;
    }


    /* how is anyone supposed to memorize the order of all these functions*/
    /* why cant i put them all in a try/catch .... i am thankful of any void function*/
    /* how can i make all the error handling clauses less repetitive? do later*/
    /* i may move the error buffer definition outside the rror clause and maybe replace the fprintf with something generic so i can put it in one handler function alongside strerror*/


    /* i copied this code over from the pure HTTP client */
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd == -1) {
        fprintf(stderr, "Fehler: Erstellung des Sockets fehlgeschlagen\n");
        perror("socket");
        return 1;
    }

    int r = connect(fd, (*res).ai_addr, (*res).ai_addrlen);
    
    if (r == -1) {
        fprintf(stderr, "Fehler: TCP-Verbindung fehlgeschlagen\n");
        perror("connect");
        close(fd);
        freeaddrinfo(res);
        return 1;
    }

    printf("verbindung erfolgreich!\n");

    /* i didnt know you needed to name your own callbacks differently than the types defined for them, i literally took hours to find out*/
    mbedtls_ssl_set_bio(&context, &fd, my_send, my_recv, NULL);
    int handshake_status = mbedtls_ssl_handshake(&context);

    if (handshake_status != 0) {
        char error[1024] = "";
        mbedtls_strerror(handshake_status, error, sizeof(error));
        fprintf(stderr, "Fehler beim TLS-Handshake: %s\n", error);
        return 1;
    }

    printf("TLS-Version: %s\n", mbedtls_ssl_get_version(&context));
    printf("Cipher Suite: %s\n", mbedtls_ssl_get_ciphersuite(&context));
    printf("ALPN-Protokoll: %s\n\n", mbedtls_ssl_get_alpn_protocol(&context));

    /* connection preface + empty settings frame*/
    unsigned char request_content[256];
    size_t request_length = 0;
    http2_start(request_content, &request_length);

    /* empty settings with ACK flag set*/
    unsigned char ack_frame[9];
    ack_settings(ack_frame);

    /* HEADERS for example.com*/
    unsigned char example_headers[256];
    size_t example_length = 0;
    example_com_headers(example_headers, &example_length);

    bool huffman_used = 0;
    size_t string_length;
    size_t used_bytes;
    unsigned char string_literal_output[256];

    read_string_literal(&(example_headers[13]), 12, &huffman_used, &string_length, &used_bytes, string_literal_output, sizeof(string_literal_output));

    h2_write(request_content, request_length, &context);
    h2_write(example_headers, example_length, &context);
    
    /* sending is more similar to receiving with mbedTLS, but i wont add the handler for all the other return values for ssl_write*/
    unsigned char response_buffer[4096];
    ssize_t recv_status = 1;
    ssize_t total_byte_count = 0;

    while (recv_status != MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
        recv_status = mbedtls_ssl_read(&context, response_buffer, sizeof(response_buffer));
        printf("ssl_read gab zurück: -0x%04zx\n", -recv_status);

        if (recv_status == MBEDTLS_ERR_SSL_WANT_READ) {
            printf("Noch keine Daten empfangen\n");
        }

        if (recv_status == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
            printf("Neues Session-Ticket vom Server erhalten\n");
        }

        if (recv_status < 0 && recv_status != MBEDTLS_ERR_SSL_WANT_READ && recv_status != MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET && recv_status != MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
            char error[1024] = "";
            mbedtls_strerror(recv_status, error, sizeof(error));
            fprintf(stderr, "Fehler beim Empfangen der Antwort: %s\n", error);
            close(fd);
            freeaddrinfo(res);
            return 1;
        }

        /* only when something was sent, print the buffer and count the bytes*/
        if (recv_status > 0) {
            printf("pufffer:\n %.*s\n\n", (int) recv_status, response_buffer);
            hexdump(response_buffer, (uint64_t) recv_status);
            bool is_settings = 0;
            parse_http_frames(response_buffer, (size_t) recv_status, &is_settings, &dynamic_table);

            if (is_settings) {
                h2_write(ack_frame, sizeof(ack_frame), &context);
                printf("Settings-ACK gesendet\n");
            }
            total_byte_count += recv_status;
        }

        if (recv_status == 0) {
            break;
        }
    }

    printf("insgesamt %zd bytes erhalten\n", total_byte_count);

    close(fd);
    mbedtls_x509_crt_free(&crt);
    mbedtls_ssl_free(&context);
    mbedtls_ssl_config_free(&config);
    freeaddrinfo(res);

    return 0;
}
