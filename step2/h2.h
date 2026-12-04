#pragma once
#include <cstdint>
#include <cstdio>
#include "hpack.h"
#include <mbedtls/ssl.h>

/* callback for mbedTLS*/
int my_send(void *ctx, const unsigned char *buf, size_t len);

/* and another callback for mbedtls*/
int my_recv(void *ctx, unsigned char *buf, size_t len);

/* turns an array of bytes and the amount of them into an integer, assuming big endian*/
uint64_t combine_bytes(unsigned char *buf, size_t len);

/* returns combined bytes in a range anywhere in a given array*/
uint64_t byte_range(unsigned char *buf, uint64_t start_pos, uint64_t end_pos);

/* returns the 8-bit HTTP/2 frame type as text*/
const char* type_str(uint8_t type_int);

/* returns request_content to be used at the start of a connection */
int http2_start(unsigned char* request_content, size_t *len);

/* creates a blank settings frame with the ACK flag set*/
int ack_settings(unsigned char *ack_frame);

/* creates a headers frame for example.com */
int example_com_headers(unsigned char *headers_frame, size_t *len);

/* parses HTTP frames in a given buffer and decides what to do, e.g. decode headers*/
int parse_http_frames(unsigned char *buf, size_t len, bool *is_settings, Table_Info *dynamic_table);

/* the send function i ACTUALLY call myself in main()*/
int h2_write(unsigned char* request_content, size_t content_length, mbedtls_ssl_context *context);