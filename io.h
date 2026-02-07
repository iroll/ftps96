#ifndef IO_H
#define IO_H

#include <sys/types.h>
#include <openssl/ssl.h>

/* I/O FUNCTION TYPES */

typedef ssize_t (*io_read_fn)(void *ctx, char *buf, size_t len);
typedef ssize_t (*io_write_fn)(void *ctx, const char *buf, size_t len);

typedef struct {
    void *ctx;
    io_read_fn  read;
    io_write_fn write;
} io_t;

/* TLS INIT AND CLEANUP */
void tls_init(void);
void tls_cleanup(void);

/* I/O FUNCTIONS */
ssize_t io_recv(void *ctx, char *buf, size_t len);
ssize_t io_send(void *ctx, const char *buf, size_t len);

/* SSL I/O FUNCTIONS */
ssize_t io_ssl_read(void *ctx, char *buf, size_t len);
ssize_t io_ssl_write(void *ctx, const char *buf, size_t len);

/* LINE READ TO BUFFER */
ssize_t read_line(io_t *io, char *buf, size_t max);

#endif /* IO_H */