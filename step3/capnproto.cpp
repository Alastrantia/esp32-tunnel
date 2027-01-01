#include <cstdint>
#include <cstdio>
#include "hexdump.h"
#include <cstdarg>
#include <cstring>

// ANSI effect numbers
// my personal selection of useful ones
#define FAT 1
#define WEAK 2
#define CURSIVE 3
#define UNDERLINED 4
#define STRIKETHROUGH 9
uint8_t heading_effects[] = {FAT, UNDERLINED, 32};

// i want nicer console outputs so this function wraps strings in ANSI codes
// this is a form of procrastination
void nice_print(uint8_t *type_array, size_t type_array_size, int indent, const char* string,  ...) {
    // please don't print more than one line in one call
    for (int tab = 0; tab < indent; tab++) {
        printf("    ");
    }
    
    for (size_t i = 0; i < type_array_size; i++) {
        // ANSI end code is usually ANSI start code + 20, except for colors
        printf("\033[%dm", type_array[i]);
    }

    va_list additional_args;
    va_start(additional_args, string);
    vprintf(string, additional_args);
    va_end(additional_args);

    // end all codes afterwards
    printf("\033[0m");
}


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

    /* printf("Bytes kombiniert: %llu, 0x%08llx\n", total_value, total_value); */
    return total_value;
}

// opposite of combine_bytes: turns value into little endian byte array
int synth_bytes(uint64_t value, int byte_len, unsigned char* buf) {
    if (byte_len > 8) {
        fprintf(stderr, "Es können nicht mehr als 8 Bytes synthetisiert werden!\n");
        return 1;
    }
    
    for (int i = 0; i < byte_len; i++) {
        uint8_t current_value = (value >> i * 8) & 0xff;
        buf[i] = current_value;
    }
    
    return 0;
}

#define STRUCT_POINTER 0
#define LIST_POINTER 1

struct Pointer_Info {
    size_t destination_byte; // CAREFUL: destination byte in buffer given to read_pointer, not absolute
    size_t destination_size;
    size_t words_amount;
    bool type; // type 0: struct, type 1: list
};

int read_pointer(unsigned char *buf, size_t len, Pointer_Info *pointer) {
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
    pointer->type = pointer_type;

    // masks just the remains of the first byte till byte 3
    int offset = (pointer_value & 0xfffffffc) >> 2;

    // THIS IS NOT TO BE USED AS AN ABSOLUTE DESTINATION IN THE ENTIRE MESSAGE!!!! JUST COUNTING FROM THE START OF THE POINTER!!!!
    pointer->destination_byte = 8 + (offset * 8);
    
    if (pointer_type == STRUCT_POINTER) {
        // bytes 4-5
        int size = (pointer_value & 0xffff00000000) >> 32; 
        pointer->words_amount = (size_t) size;
        // bytes 6-7
        uint16_t pointer_amount = (pointer_value & 0xffff000000000000) >> 48;
        pointer->destination_size = (size_t) pointer_amount * 8;
    }

    if (pointer_type == LIST_POINTER) {
        // 3 rightmost bits of byte 4
        int size_code = (pointer_value & 0x0700000000) >> 32;
        int element_size = 0;

        // element size: one byte
        // i will not encode the entire table right now, so the value is ONLY set to work for the test payload
        if (size_code == 2) element_size = 1;

       
        // rest of byte 4-byte 7
        uint32_t element_count = (pointer_value & 0xfffffff800000000) >> 35;
        pointer->destination_size = (size_t) element_count * element_size;
    }

    // maybe i should have FUCKING SHIFTED IT BEFORE APPLYING THE BITMASKS

    return 0;
}

int make_struct_pointer(int32_t offset_words, uint16_t words_amount, int pointer_amount, unsigned char *buf, size_t len) {
    if (len != 8) { fprintf(stderr, "Puffer muss 8 Bytes groß sein!\n"); return 1; }

    // set it as a struct pointer
    buf[0] = 0;
    
    // 30 bit signed integers are horrifying
    if (offset_words > 0x1fffffff || offset_words < -0x20000000) { fprintf(stderr, "Offset passt nicht in 2 3/4 Bytes und kann nicht enkodiert werden\n"); return 1; }
    
    // ITS 2 3/4 BYTES WHAT DO I DO NOOOOOOOUUUUUUUUUU
    int32_t first_four_bytes = offset_words << 2;
    
    synth_bytes(first_four_bytes, 4, buf);
    synth_bytes(words_amount, 2, &buf[4]);
    synth_bytes(pointer_amount, 2, &buf[6]);
    
    return 0;
}

int make_list_pointer(int32_t offset_words, uint8_t element_size_code, uint32_t element_amount, unsigned char *buf, size_t len) {
    if (len != 8) { fprintf(stderr, "Puffer muss 8 Bytes groß sein!\n"); return 1; }    
    if (offset_words > 0x1fffffff || offset_words < -0x20000000) { fprintf(stderr, "Offset passt nicht in 2 3/4 Bytes und kann nicht enkodiert werden\n"); return 1; }
    if (element_size_code > 0b111) { fprintf(stderr, "Element-Größen-Code passt nicht in 3 bits!!\n"); return 1; }
    if (element_amount > 0x1fffffff) { fprintf(stderr, "Element-Amount größer als 29 bits!\n"); return 1; }
    
    int32_t first_four_bytes = (offset_words << 2);
    first_four_bytes |= 0b01; // its a LIST POINTER
    synth_bytes(first_four_bytes, 4, buf);
    
    // contain element size code and amount of elements
    int32_t second_four_bytes = (element_amount << 3);
    second_four_bytes |= element_size_code;
    synth_bytes(second_four_bytes, 4, &buf[4]);
    
    return 0;
}

/*
root pointer comes after segment table; segment table:
    - 4 bytes for the size of the table - 1
    - 4 bytes for every segment: size of that segment
    - padding so entire segment block sits at word border
 */
int make_segment_table(uint32_t segment_amount, uint32_t *segment_sizes, unsigned char *out_buf, size_t out_len, size_t *used_bytes) {
    bool needs_padding = (segment_amount % 2) == 0;
    *used_bytes = 4 + segment_amount * 4 + (4 * needs_padding);
    
    if (*used_bytes > out_len) { fprintf(stderr, "Out-buf zu klein für Segment-Table!\n"); return 1; }
    
    synth_bytes(segment_amount - 1, 4, out_buf);
    for (uint32_t i = 0; i < segment_amount; i++) {
        synth_bytes(segment_sizes[i], 4, &out_buf[4 + i  * 4]);
    }
    
    if (needs_padding) {
        synth_bytes(0, 4, &out_buf[4 + segment_amount * 4]);
    }
    
    return 0;
}

int make_bootstrap_payload(uint8_t *bootstrap_buf, size_t len) {
    if (len != 48) { fprintf(stderr, "Puffer muss 48 Bytes groß sein!\n"); return 1; }
    
    // create the segment table and root pointer
    uint32_t segment_sizes[] = {5};
    size_t used_bytes;
    make_segment_table(1, segment_sizes, bootstrap_buf, len, &used_bytes);
    make_struct_pointer(0, 1, 1, &bootstrap_buf[used_bytes], 8);
    used_bytes += 8;
    
    // create a Message Struct with an 8-byte payload with just the discriminant in it
    uint16_t discriminant = 8; // line 244 rpc.capnp
    synth_bytes(discriminant, 8, &bootstrap_buf[used_bytes]);
    used_bytes += 8;
    
    // create a pointer to the Bootstrap struct, 8 bytes again
    make_struct_pointer(0, 1, 1, &bootstrap_buf[used_bytes], 8);
    used_bytes += 8;
    
    uint32_t question_id = 7;
    synth_bytes(question_id, 8, &bootstrap_buf[used_bytes]);
    used_bytes += 8;
    
    // this is for deprecatedObjectId, the pointer is nulled....
    synth_bytes(0, 8, &bootstrap_buf[used_bytes]);
    
    return 0;
}

// very similar creation procedure to make_bootstrap_payload
int make_call_payload(uint8_t *bootstrap_buf, size_t len) {
    if (len != 112) { fprintf(stderr, "Puffer muss 112 Bytes groß sein!\n"); return 1; }
    
    // 13 instead of 5 since the Call Struct is bigger than the Bootstrap one
    uint32_t segment_sizes[] = {13};
    size_t used_bytes;
    make_segment_table(1, segment_sizes, bootstrap_buf, len, &used_bytes);
    make_struct_pointer(0, 1, 1, &bootstrap_buf[used_bytes], 8);
    used_bytes += 8;
    
    uint16_t discriminant = 2; // line 245 rpc.capnp
    synth_bytes(discriminant, 2, &bootstrap_buf[used_bytes]);
    used_bytes += 8;
    
    make_struct_pointer(0, 3, 3, &bootstrap_buf[used_bytes], 8);
    used_bytes += 8;
    
    uint32_t question_id = 1;
    synth_bytes(question_id, 4, &bootstrap_buf[used_bytes]);
    used_bytes += 4;
    
    uint16_t method_id = 2;
    synth_bytes(method_id, 2, &bootstrap_buf[used_bytes]);
    used_bytes += 4;
    // the id uses only 2 bytes but the interface id still only starts at byte 8 in the payload so i add another two
    
    uint64_t interface_id = 0xf71695ec7fe85497;
    synth_bytes(interface_id, 8, &bootstrap_buf[used_bytes]);
    used_bytes += 8;
    
    used_bytes += 8;
    
    make_struct_pointer(2, 1, 1, &bootstrap_buf[56], 8);
    
    // skip the empty sections and continue at byte 80
    used_bytes = 80;
    
    // next, create a MessageTarget, 4 bytes for importedCap, line 963 rpc.capnp
    uint32_t import_id = 0;
    synth_bytes(import_id, 4, &bootstrap_buf[used_bytes]);
    used_bytes += 4;
    
    // want: promisedAnswer, not importedCap
    uint16_t target_discriminant = 1;
    synth_bytes(target_discriminant, 2, &bootstrap_buf[used_bytes]);
    // this is the last value in the payload, so it is filled to the next word boundary
    used_bytes += 4;
    
    // point directly to the struct that follows
    make_struct_pointer(0, 1, 1, &bootstrap_buf[used_bytes], 8);
    used_bytes += 8;
    
    question_id = 7;
    synth_bytes(question_id, 4, &bootstrap_buf[used_bytes]);
    // this is the last value in the payload, so it is filled to the next word boundary
    used_bytes += 8;
    
    // create a null pointer for the List of Ops
    synth_bytes(0, 8, &bootstrap_buf[used_bytes]);
    return 0;
}

struct Capn_Payload {
    size_t len;
    unsigned char content[256];
};

// add payload to given array of out-payloads with checks and everything
int add_capn_payload(Capn_Payload *payload, unsigned char *payload_buf, size_t payload_size, size_t *payload_counter, Capn_Payload *output_payloads, size_t output_payloads_size) {
    if (*payload_counter >= output_payloads_size) {
        fprintf(stderr, "Zu viele (%zu) Payloads: kein Platz mehr im payload-output-array (Größe: %zu)\n", *payload_counter, output_payloads_size);
        return 1;
    }
    
    if (payload_size > sizeof(payload->content)) {
        fprintf(stderr, "Payload (%zu Bytes) zu groß für Capn_Payload (max. %zu Bytes)!\n", payload_size, sizeof(payload->content[0]));
        return 1;
    }
    
    payload->len = payload_size;
    memcpy(payload->content, payload_buf, payload_size);
    
    output_payloads[*payload_counter] = *payload;
    *payload_counter += 1;
    return 0;
}

// assumes the buffer starts at a struct pointer it can follow
int read_struct(unsigned char *buf, int max_depth, int current_depth, int byte_offset, Capn_Payload *output_payloads, size_t output_payloads_size, size_t *payload_counter) {
    if (current_depth > max_depth) {
        fprintf(stderr, "Fehler: Maximale Tiefe von %d überschritten!\n", max_depth);
        return 1;
    }
    
    Pointer_Info pointer;
    Capn_Payload payload;
    
    nice_print(heading_effects, sizeof(heading_effects), current_depth, "Auslesen des Pointers:\n");
    read_pointer(buf, 8, &pointer);
    
    
    if (pointer.type != STRUCT_POINTER) {
        unsigned char list_effects[] = {35}; // magenta
        nice_print(list_effects, sizeof(list_effects), current_depth, "Listen-Pointer erreicht!\n");
        hexdump(&buf[pointer.destination_byte], pointer.destination_size, current_depth);
        
        int status = add_capn_payload(&payload, &buf[pointer.destination_byte], pointer.destination_size, payload_counter, output_payloads, output_payloads_size);
        if (status != 0) return 1;
        
        return 0;
    }
    
    unsigned char jump_effects[] = {36}; // cyan
    nice_print(jump_effects, sizeof(jump_effects), current_depth, "Sprung zu Byte %zu\n", byte_offset + pointer.destination_byte);
    
    if (pointer.words_amount != 0) {
        unsigned char struct_size_effects[] = {34}; // blue
        nice_print(struct_size_effects, sizeof(struct_size_effects), current_depth, "Größe des Struct-Payloads: %zu Bytes\n", pointer.words_amount * 8);
        hexdump(&buf[pointer.destination_byte], pointer.words_amount * 8, current_depth);
        
        int status = add_capn_payload(&payload, &buf[pointer.destination_byte], pointer.words_amount * 8, payload_counter, output_payloads, output_payloads_size);
        if (status != 0) return 1;
        
    } else {
        unsigned char empty_payload_effects[] = {32}; // green
        nice_print(empty_payload_effects, sizeof(empty_payload_effects), current_depth, "Leerer Struct-Payload!\n");
    }
    
    int pointer_amount = pointer.destination_size / 8;
    
    for (int i = 0; i < pointer_amount; i++) {
        size_t pointer_position = pointer.destination_byte + pointer.words_amount * 8 + i * 8; 
        
        read_struct(&buf[pointer_position], max_depth, current_depth + 1, byte_offset + pointer_position, output_payloads, output_payloads_size, payload_counter);
    }
    
    return 0;
}

#define ERROR 0
#define CONNECTION_DETAILS 1

// to keep read_struct working for any capnproto payload, the cloudflared-specific parts will be moved out into wrapper functions
// like this one for ConnectionResponse

/* Reference from cloudflared schema in cloudflared/tunnelrpc/proto/tunnelrpc.capnp
struct ConnectionDetails @0xb5f39f082b9ac18a {
    # identifier of this connection
    uuid @0 :Data;
    # airport code of the colo where this connection landed
    locationName @1 :Text;
    # tells if the tunnel is remotely managed
    tunnelIsRemotelyManaged @2: Bool;
}
    
struct ConnectionError @0xf5f383d2785edb86 {
    cause @0 :Text;
    # How long should this connection wait to retry in ns
    retryAfter @1 :Int64;
    shouldRetry @2 :Bool;
}
    
struct ConnectionDetails @0xb5f39f082b9ac18a {
    # identifier of this connection
    uuid @0 :Data;
    # airport code of the colo where this connection landed
    locationName @1 :Text;
    # tells if the tunnel is remotely managed
    tunnelIsRemotelyManaged @2: Bool;
}
*/
int read_conn_response(Capn_Payload *buf, size_t len) {
    Capn_Payload conn_res_payload = buf[0];
    uint16_t discriminant = combine_bytes(conn_res_payload.content, 2);
    
    printf("Response-Typ: ");
    printf((discriminant == 0) ? "error\n" : (discriminant == 1) ? "ConnectionDetails\n" : "Unbekannt\n");
    
    if (discriminant == CONNECTION_DETAILS) {
        Capn_Payload conn_details_payload = buf[1];
        bool remotely_managed = conn_details_payload.content[0] & 0x01;
        
        printf("remotely-managed: %s\n", (remotely_managed == 1) ? "true" : "false");
        
        Capn_Payload uuid = buf[2];
        
        printf("uuid: ");
        for (size_t i = 0; i < uuid.len; i++) {
            printf("%02x", uuid.content[i]);
        }
        printf("\n");
        
        Capn_Payload location_name = buf[3];
        printf("locationName: %.*s\n", (int) location_name.len, location_name.content);
        
    } else if (discriminant == ERROR) {
        
        Capn_Payload conn_error_payload = buf[1];
        uint64_t retry_after = combine_bytes(conn_error_payload.content, 8);
        
        printf("retry-after: %llu\n", retry_after);
        bool shouldRetry = conn_error_payload.content[8] & 0x01;
        printf("should-retry: %s\n", shouldRetry ? "true" : "false");
        
        Capn_Payload cause = buf[2];
        printf("cause: %.*s\n", (int) cause.len, cause.content);
    }
    return 0;
}

// expects buffer from message response reader function WITHOUT THE FIRST PAYLOAD that determines the message type
void read_call(Capn_Payload *buf, size_t len) {
    /* 
    questionId: UInt32, interfaceId: UInt64, methodId: UInt16
    the struct payload is still longer than that for the other values, though they're not set and ill ignore them
    */
    Capn_Payload payload = buf[0];
    uint32_t question_id = combine_bytes(payload.content, 4);
    printf("Question-ID: %d\n", question_id);
    
    
    printf("Interface-ID: ");
    for (size_t i = 15; i > 7; i--) {
        printf("%02x", payload.content[i]);
    }
    printf("\n");
    
    uint16_t method_id = combine_bytes(&payload.content[4], 2);
    printf("Method-ID: %d\n", method_id);
    
}

const char* message_type_str(uint16_t type) {
    if (type > 13) {
        return "Unbekannter Message-Typ";
    }
    
    const char* types[] = {"unimplemented", "abort", "call", "return", "finish", "resolve", "release",
         "obsoleteSave", "bootstrap", "obsoleteDelete", "provide", "accept", "join", "disembargo"};
    return types[type];
}

const char* return_type_str(uint16_t type) {
    if (type > 5) {
        return "Unbekannter Return-Typ";
    }
    
    const char* types[] = {"results", "exception", "canceled",
         "resultsSentElsewhere", "takeFromOtherQuestion", "acceptFromThirdParty"};
    return types[type];
}

const char* exception_type_str(uint16_t type) {
    if (type > 3) {
        return "Unbekannter Return-Typ";
    }
    
    const char* types[] = {"failed", "overloaded", "disconnected", "unimplemented"};
    return types[type];
}

/*reason @0 :Text;
  type @3 :Type;
  obsoleteIsCallersFault @1 :Bool;
  obsoleteDurability @2 :UInt16;
  trace @4 :Text;*/
void read_exception(Capn_Payload *buf, size_t len) {
    Capn_Payload exception_payload = buf[0];
    uint16_t exception_type = combine_bytes(&exception_payload.content[4], 2);
    
    printf("Exception-Typ: %s\n", exception_type_str(exception_type));
    Capn_Payload reason = buf[1];
    printf("Reason: %s\n", reason.content);
}

void read_return(Capn_Payload *buf, size_t len) {
    Capn_Payload message_payload = buf[0];
    uint32_t answer_id = combine_bytes(message_payload.content, 4);
    printf("Answer-ID: %d\n", answer_id);
    
    
    // NASTY: field has a default value, meaning this is not the value directly, but XOR of the default......
    // 1 = false, 0 = true
    bool release_param_caps = message_payload.content[4] & 0x01;
    printf("Release-Param-Caps: %s\n", release_param_caps ? "false" : "true");
    
    uint16_t discriminant = combine_bytes(&message_payload.content[6], 2);
    printf("Diskriminante: %d\n", discriminant);
    printf("Typ als String: %s\n", return_type_str(discriminant));
    
    // if its a result, i will just BLINDLY assume its a ConnectionResponse
    if (discriminant == 0) {
        read_conn_response(&buf[1], len - 1);
    } else if (discriminant == 1) { // exception
        read_exception(&buf[1], len - 1);
    }
}

int read_message_response(Capn_Payload *buf, size_t len) {
    Capn_Payload message_payload = buf[0];
    uint16_t message_type = combine_bytes(message_payload.content, 2);
    
    printf("Message-Typ: %s\n", message_type_str(message_type));
    
    // incase its a bootstrap message
    if (message_type == 8) {
        Capn_Payload question_id_payload = buf[1];
        uint32_t question_id = combine_bytes(question_id_payload.content, 4);
        printf("Question-ID: %d\n", question_id);
    } else if (message_type == 2) {
        read_call(&buf[1], len - 1);
    } else if (message_type == 3) {
        read_return(&buf[1], len - 1);
    }
    return 0;
}

void debug_payloads(Capn_Payload *buf, size_t len) {
    printf("Anzahl der Payloads: %zu\n\n", len);
    for (size_t i = 0; i < len; i++) {
        printf("Länge des %zu-ten payloads: %zu\n", i + 1, buf[i].len);
        printf("Inhalt: ");
        hexdump(buf[i].content, (uint64_t) buf[i].len);
        printf("\n");
    }
}

int read_segment_table(unsigned char *buf, size_t len, size_t *used_bytes, uint64_t *segment_sizes_buf, size_t segment_sizes_buf_len) {
    if (len < 4) {
        fprintf(stderr, "Segment-Tabelle kann nicht gelesen werden: Puffer muss mindestens 4 Bytes groß sein\n");
        return 1;
    }

    // there is always at least one segment in a messsage, even if the bytes add up to 0
    int segment_count = combine_bytes(buf, 4) + 1;
    
    nice_print(heading_effects, sizeof(heading_effects), 0, "%d Segment(e) gefunden!\n", segment_count);

    for (int i = 0; i < segment_count; i++) {
        int list_index = (i + 1) * 4;

        uint64_t current_segment_size = combine_bytes(&buf[list_index], list_index + 4);
        printf("Größe von Segment %d: %llu Words\n", i + 1, current_segment_size);

        if (i + 1 < (int) segment_sizes_buf_len) {
            segment_sizes_buf[i] =  current_segment_size;
        }
    }

    printf("\n");

    *used_bytes = 4 + (segment_count * 4);
    printf("Verwendete Bytes bei der Segment-Tabelle: %zu\n", *used_bytes);

    // if there's an uneven number of segments and used_bytes is not at a word boundary, 4 bytes of padding are added
    if (segment_count % 2 == 0) *used_bytes += 4;

    return 0;
}

int decode_message(unsigned char *buf, size_t len) {
    // the first few bytes of the message are read for the segment table
    size_t segment_table_used_bytes = 0;
    uint64_t segment_sizes_buf[256] = {};

    read_segment_table(buf, len, &segment_table_used_bytes, segment_sizes_buf, sizeof(segment_sizes_buf));
    printf("\n");
    printf("Beginn des Root-Pointers: byte %zu\n", segment_table_used_bytes);
    printf("Länge des Root-Pointers: IMMER 8 Bytes/1 Word\n\n");

    Capn_Payload output_payloads[16];
    size_t output_payloads_size = sizeof(output_payloads) / sizeof(output_payloads[0]);
    size_t payload_counter = 0;
    
    read_struct(&buf[segment_table_used_bytes], 10, 0, segment_table_used_bytes, output_payloads, output_payloads_size, &payload_counter);
    
    /*
    printf("Debugging - Gelesene Payloads: \n");
    debug_payloads(output_payloads, payload_counter); 
    */
    
    // read_conn_response(output_payloads, payload_counter);
    read_message_response(output_payloads, payload_counter);
    
    return 0;
}

int main() {
    // unsigned char bytes[] = {0x05, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00};
    // combine_bytes(bytes, sizeof(bytes));

    // unsigned char struct_pointer[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00};
    // read_pointer(struct_pointer, sizeof(struct_pointer));
    // printf("\n\n");

    // unsigned char list_pointer[] = {0x05, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00};
    // read_pointer(list_pointer, sizeof(list_pointer));
    // printf("\n\n");

    /* this should decode a segment table with one element, the root pointer, a struct pointer and a list pointer*/
    // unsigned char test_message[] = {0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00,
    //                                 0x05, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00,
    //                                 0x61, 0x62, 0x63, 0x00, 0x00, 0x00, 0x00, 0x00, 0xde, 0xad, 0xbe, 0xef, 0x00, 0x00, 0x00, 0x00};
    
    // this test payload adds actual values in the struct payload that dont have pointers
    // unsigned char connection_details[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 
    //     0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x82, 0x00, 0x00, 0x00, 
    //     0x09, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00, 0x5f, 0x3a, 0x9c, 0x1e, 0x7b, 0x24, 0x4d, 0x0a, 
    //     0x9e, 0x61, 0xc8, 0x2f, 0x04, 0xb7, 0xd3, 0x59, 0x46, 0x52, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 
    // };

    // this one is a :union with ConnectionDetails and ConnectionError
    // this particular example happens to be ConnectionDetails because byte 16-17 are set to 1
    // unsigned char union_details[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 
    //     0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 
    //     0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x82, 0x00, 0x00, 0x00, 
    //     0x09, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00, 0x5f, 0x3a, 0x9c, 0x1e, 0x7b, 0x24, 0x4d, 0x0a, 
    //     0x9e, 0x61, 0xc8, 0x2f, 0x04, 0xb7, 0xd3, 0x59, 0x46, 0x52, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 
    // };
    
    // another one with the result ConnectionDetails just to be sure
    // unsigned char union_details_2[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00,
    //     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x4a, 0x00, 0x00, 0x00,
    //     0x09, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00, 0xab, 0xde, 0xfa, 0xfa, 0xfa, 0xfa, 0xea, 0xaa,
    //     0xa1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x44, 0x4f, 0x47, 0x00, 0x00, 0x00, 0x00, 0x00,
    // };
    
    // this time ConnectionError, still ConnectionResponse
    // unsigned char union_error[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x01, 0x00,
    //     0x7b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    //     0x01, 0x00, 0x00, 0x00, 0x7a, 0x00, 0x00, 0x00, 0x73, 0x6b, 0x69, 0x62, 0x69, 0x64, 0x69, 0x20,
    //     0x74, 0x6f, 0x69, 0x6c, 0x65, 0x74, 0x00, 0x00,
    // };
    
    // full RPC message this time generated with rpc.capnp, bootstrap, questionId = 7
    // unsigned char bootstrap_rpc_message[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // };
    
    // this one is a full message with a call struct with some values, but not all of them set for simplicity
    // questionId, interfaceId and methodId are set
    // unsigned char call_rpc_message[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x03, 0x00,
    //     0x01, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x97, 0x54, 0xe8, 0x7f, 0xec, 0x95, 0x16, 0xf7,
    //     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    //     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // };
    
    
    // Message -> Return -> Payload -> (return of registerConnection) -> ConnectionResponse -> ConnectionDetails
    // its a bit nested but this is getting more similar to something the cf edge would actually send over the network
    // unsigned char return_rpc_message[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x01, 0x00,
    //     0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    //     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
    //     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00,
    //     0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x82, 0x00, 0x00, 0x00,
    //     0x09, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00, 0x5f, 0x3a, 0x9c, 0x1e, 0x7b, 0x24, 0x4d, 0x0a,
    //     0x9e, 0x61, 0xc8, 0x2f, 0x04, 0xb7, 0xd3, 0x59, 0x46, 0x52, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00,
    // };
    
    // shortened to end at the first Return payload for testing + different values
    // unsigned char return_rpc_message_2[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x01, 0x00,
    //     0x78, 0x56, 0x34, 0x12, 0x03, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    //     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // };
    
    // here we go again, another message, this time with an Exception
    // unsigned char message_exception[] = {
    //     0x00, 0x00, 0x00, 0x00, 0x0b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    //     0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x01, 0x00,
    //     0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    //     0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
    //     0x05, 0x00, 0x00, 0x00, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    //     0x65, 0x64, 0x67, 0x65, 0x20, 0x6f, 0x76, 0x65, 0x72, 0x6c, 0x6f, 0x61, 0x64, 0x65, 0x64, 0x00,
    // };
    
    // decode_message(union_details, sizeof(union_details));
    // decode_message(union_details_2, sizeof(union_details_2));
    // decode_message(union_error, sizeof(union_error));
    // decode_message(bootstrap_rpc_message, sizeof(bootstrap_rpc_message));
   //  decode_message(call_rpc_message, sizeof(call_rpc_message));
   // decode_message(message_exception, sizeof(message_exception));
   
//    uint8_t out_buf[8];
//    synth_bytes(7, 4, out_buf);
//    hexdump(out_buf, 4);
//    synth_bytes(0x12345678, 4, out_buf);
//    hexdump(out_buf, 4);
//    synth_bytes(0xf71695ec7fe85497, 8, out_buf);
//    hexdump(out_buf, 8);

    // uint8_t out_buf[8];
    // make_struct_pointer(0, 1, 1, out_buf, 8);
    // hexdump(out_buf, 8);
    // make_struct_pointer(1, 0, 1, out_buf, 8);
    // hexdump(out_buf, 8);
    // make_struct_pointer(1000, 2, 3, out_buf, 8);
    // hexdump(out_buf, 8);
    
    // uint8_t bootstrap_buf[48];
    // make_bootstrap_payload(bootstrap_buf, sizeof(bootstrap_buf));
    // hexdump(bootstrap_buf, sizeof(bootstrap_buf));
    // decode_message(bootstrap_buf, sizeof(bootstrap_buf));
    
    // uint8_t call_buf[112];
    // memset(call_buf, 0, sizeof(call_buf));
    // make_call_payload(call_buf, sizeof(call_buf));
    // hexdump(call_buf, sizeof(call_buf));
    // decode_message(call_buf, sizeof(call_buf));
    
    uint8_t list_buf[8];
    make_list_pointer(1, 2, 16, list_buf, 8);
    hexdump(list_buf, 8);
}