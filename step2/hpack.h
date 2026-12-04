#pragma once
#include <cstdint>
#include <cstdio>

#define MAX_DYNAMIC_TABLE_SIZE 4096 // bytes as defined in the RFC

/* read integer/length from puffer as described in RFC 7541 section 5.1*/
int read_prefix_integer(unsigned char *buf, size_t len, int *integer, int prefix_size, size_t *used_bytes);

/* i am fearing this*/
int decode_huffman(unsigned char *in_buf, size_t len, unsigned char *out_buf, size_t out_buf_capacity, size_t *written_bytes);

// argument list so ugly i had to wrap it around lines
int read_string_literal(
        unsigned char *in_buf, 
        size_t buf_len, 
        bool *huffman_used, 
        size_t *string_length, 
        size_t *used_bytes, 
        unsigned char* out_buf, 
        size_t out_buf_capacity
    );

/* definitions for header field representations*/
#define INDEXED_HEADER_FIELD 0b1000
#define LITERAL_HEADER_FIELD_INDEX 0b0100
#define LITERAL_HEADER_FIELD_NO_INDEX 0b0000
#define LITERAL_HEADER_FIELD_NEVER_INDEX 0b0001
#define DYNAMIC_TABLE_SIZE_UPDATE 0b0010

uint8_t read_header_prefix(uint8_t first_byte, uint8_t *type);

struct Dynamic_Table_Entry {
    unsigned char name[256];
    unsigned char value[256];
};

struct Table_Info {
    Dynamic_Table_Entry entries[4096];
    size_t used_entries;
    size_t used_bytes; // 256 + 256 + 32 bytes per entry at current sizes
    size_t max_size; // also in BYTES, not entries, this is the VARIABLE one that can be changed at runtime!
    size_t max_rfc_size; // maximum size as defined in the RFC! 4096 BYTES!
};

// throw out old entries until table->used_bytes is below target size
int make_table_smaller(Table_Info *table, size_t target_size);

// inserts new table_entry at index 62 and moves all existing entries down
int add_dynamic_table_entry(Table_Info *table, const char *name, const char *value);

// read_header_field is only static inside of hpack.cpp as it is not intended to be used from the outside
// could probably make a lot more functions here static, but did it for this one specifically because it had soooo many params

/* read HPACK-encoded header block */
int read_header_block(unsigned char *buf, size_t len, Table_Info *dynamic_table);

