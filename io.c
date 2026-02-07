#include "io.h"
#include <sys/socket.h>
#include <openssl/ssl.h>
#include <openssl/err.h>

/* TLS INIT AND CLEANUP */
void tls_init(void) {
    // Automatic in OpenSSL 1.1.0+
}

void tls_cleanup(void) {
    // Automatic in OpenSSL 1.1.0+
}

/* I/O FUNCTIONS */
ssize_t io_recv(void *ctx, char *buf, size_t len) {
    // Cast the pointer value back to an int
    int fd = (int)(long)ctx; 
    return recv(fd, buf, len, 0);
}

ssize_t io_send(void *ctx, const char *buf, size_t len) {
    // Cast the pointer value back to an int
    int fd = (int)(long)ctx;
    return send(fd, buf, len, 0);
}

/* SSL I/O FUNCTIONS */
ssize_t io_ssl_read(void *ctx, char *buf, size_t len) {
    SSL *ssl = (SSL *)ctx;
    return SSL_read(ssl, buf, len);
}

ssize_t io_ssl_write(void *ctx, const char *buf, size_t len) {
    SSL *ssl = (SSL *)ctx;
    return SSL_write(ssl, buf, len);
}

/* LINE READ TO BUFFER */

ssize_t read_line(io_t *io, char *buf, size_t max) {
    size_t i = 0;
    char c;

    while (i < max - 1) {
        ssize_t n = io->read(io->ctx, &c, 1);
        if (n <= 0) return n;
        buf[i++] = c;
        if (c == '\n') break;
    }

    buf[i] = '\0';
    return i;
}