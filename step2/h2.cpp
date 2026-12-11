#include "h2.h"
#include <psa/crypto.h>
#include <cstdio>
#include <netdb.h>
#include <arpa/inet.h>
#include <mbedtls/ssl.h>
#include <mbedtls/error.h>
/* not using mbedTLS networking stack, had to add this for error constants*/
#include <mbedtls/net_sockets.h>
#include <cstring>
#include "hexdump.h"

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

//turns an array of bytes and the amount of them into an integer, assuming big endian
uint64_t combine_bytes(unsigned char *buf, size_t len) {
    /* buf[0] is the most significant byte*/

    if (len > 8) {
        printf("Bytes können nicht kombiniert werden, keine >64-Bit verschiebung möglich");
        return 1;
    }

    uint64_t total_value = 0;
    // looping from right to left
    for (int i = len; i > 0; i--) {
        // and then taking the actual bytes from left to right
        unsigned char current_byte = buf[len - i];
        /* printf("aktuelles byte in dezimal: %d, in hex: %0x \n", current_byte, current_byte); */

        //  current byte is shifted left by 8 * i-1, i starts high and goes down, so shifts get lower every byte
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