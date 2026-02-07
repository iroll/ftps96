#ifndef NET_H
#define NET_H

#include "io.h"
#include <openssl/ssl.h>

/* TCP CONNECT */
int tcp_connect(const char *host, const char *port);

/* ESTABLISH_DATA_IO */
/* Helper for securing 'Data' channels */
/* 'Control' channels are handled explicitly in main() */
int establish_data_io(const char *host, const char *port, io_t *out_io);

/* UPGRADE DATA CHANNEL TO TLS */
int upgrade_data_to_tls(io_t *data_io, int data_fd, SSL_CTX *ctx, SSL *control_ssl);

#endif /* NET_H */