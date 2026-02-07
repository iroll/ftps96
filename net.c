#include "net.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <openssl/ssl.h>
#include <openssl/err.h>

/* ESTABLISH_DATA_IO */
/* Helper for securing 'Data' channels */
/* 'Control' channels are handled explicitly in main() */

int establish_data_io(const char *host, const char *port, io_t *out_io) {
    int fd = tcp_connect(host, port);
    if (fd < 0) return -1;

    // Start with plaintext - TLS upgrade happens after command is sent
    out_io->ctx = (void *)(long)fd;
    out_io->read = io_recv;
    out_io->write = io_send;

    return fd;
}

// net.c

int upgrade_data_to_tls(io_t *data_io, int data_fd, SSL_CTX *ctx, SSL *control_ssl) {
    SSL *ssl = SSL_new(ctx);
    if (!ssl) {
        ERR_print_errors_fp(stderr);
        return -1;
    }

    // Try to reuse the session from the control channel
    if (control_ssl) {
        SSL_SESSION *sess = SSL_get0_session(control_ssl);
        if (sess) {
            SSL_set_session(ssl, sess);
        }
    }

    SSL_set_fd(ssl, data_fd);
    
    if (SSL_connect(ssl) <= 0) {
        ERR_print_errors_fp(stderr);
        SSL_free(ssl);
        return -1;
    }
    
    data_io->ctx = ssl;
    data_io->read = io_ssl_read;
    data_io->write = io_ssl_write;
    return 0;
}

/* TCP CONNECT */

int tcp_connect(const char *host, const char *port) {
    struct addrinfo hints = {0}, *res, *rp;
    int sock = -1;

    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(host, port, &hints, &res) != 0)
        return -1;

    for (rp = res; rp; rp = rp->ai_next) {
        sock = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sock < 0) continue;
        if (connect(sock, rp->ai_addr, rp->ai_addrlen) == 0)
            break;
        close(sock);
        sock = -1;
    }

    freeaddrinfo(res);
    
    // Set timeouts on the socket
    if (sock >= 0) {
        struct timeval timeout;
        timeout.tv_sec = 30;
        timeout.tv_usec = 0;
        if (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
            perror("setsockopt SO_RCVTIMEO");
        }        
        if (setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
            perror("setsockopt SO_SNDTIMEO");
        }
    }
    
    return sock;
}