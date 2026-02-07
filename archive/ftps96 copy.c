/* FTPS 96 */
/* a minimal FTPS implementation in C in the spirit of '96*/

/* PREAMBLE */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <arpa/inet.h>
#include <openssl/ssl.h>
#include <openssl/err.h>

#define FTP_BUFSZ 1024

/* I/O FUNCTION TYPES */

typedef ssize_t (*io_read_fn)(void *ctx, char *buf, size_t len);
typedef ssize_t (*io_write_fn)(void *ctx, const char *buf, size_t len);

typedef struct {
    void *ctx;
    io_read_fn  read;
    io_write_fn write;
} io_t;

    // TLS INIT AND CLEANUP
static void tls_init(void) {
    SSL_load_error_strings();
    OpenSSL_add_ssl_algorithms();
}

static void tls_cleanup(void) {
    EVP_cleanup();
}

    // I/O FUNCTIONS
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

    // SSL I/O FUNCTIONS
static ssize_t io_ssl_read(void *ctx, char *buf, size_t len) {
    SSL *ssl = (SSL *)ctx;
    return SSL_read(ssl, buf, len);
}

static ssize_t io_ssl_write(void *ctx, const char *buf, size_t len) {
    SSL *ssl = (SSL *)ctx;
    return SSL_write(ssl, buf, len);
}

/* FTP RESPONSE STRUCTURE */
typedef struct {
    int code;
    char line[FTP_BUFSZ];
} ftp_response_t;

/* FORWARD DECLARATIONS */
int tcp_connect(const char *host, const char *port);
int ftp_read_response(io_t *io, ftp_response_t *resp);
int ftp_send_cmd(io_t *io, const char *cmd);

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

int upgrade_data_to_tls(io_t *data_io, int data_fd, SSL_CTX *ctx) {
    SSL *ssl = SSL_new(ctx);
    if (!ssl) {
        return -1;
    }
    SSL_set_fd(ssl, data_fd);
    if (SSL_connect(ssl) <= 0) {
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
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    }
    
    return sock;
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

/* FTP READ RESPONSE */

int ftp_read_response(io_t *io, ftp_response_t *resp) {
    char buf[FTP_BUFSZ];
    int code = -1;
    int multiline = 0;

    while (1) {
        if (read_line(io, buf, sizeof(buf)) <= 0)
            return -1;

        // Echo server response
        printf("< %s", buf);

        // First line: parse code
        if (code < 0) {
            if (strlen(buf) < 4 ||
                buf[0] < '0' || buf[0] > '9' ||
                buf[1] < '0' || buf[1] > '9' ||
                buf[2] < '0' || buf[2] > '9') {
                fprintf(stderr, "invalid FTP response: %s", buf);
                return -1;
            }

            code = atoi(buf);
            multiline = (buf[3] == '-');
        }

        // End condition
        if (!multiline ||
            (atoi(buf) == code && buf[3] == ' ')) {
            resp->code = code;
            strncpy(resp->line, buf, sizeof(resp->line) - 1);
            resp->line[sizeof(resp->line) - 1] = '\0';
            return 0;
        }
    }
}

/* FTP COMMAND SEND */

int ftp_send_cmd(io_t *io, const char *cmd) {
    return io->write(io->ctx, cmd, strlen(cmd));
}

/* MAIN */

#include "ftpcommands.c"

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s user:pass@host:port\n", argv[0]);
        return 1;
    }

    // 1. PARSE ARGUMENTS
    char *user = NULL, *pass = NULL, *host = NULL, *port = "21"; // Default port
    char *input = argv[1];

    // 1.1 Find the '@' to separate credentials from the host
    char *at = strchr(input, '@');
    if (!at) {
        fprintf(stderr, "Error: Missing '@' delimiter (format: user:pass@host:port)\n");
        return 1;
    }
    *at = '\0';        // Split string: input is now just "user:pass"
    host = at + 1;     // host starts after the '@'

    // 1.2 Split user:pass
    char *colon1 = strchr(input, ':');
    if (!colon1) {
        fprintf(stderr, "Error: Missing ':' in credentials\n");
        return 1;
    }
    *colon1 = '\0';
    user = input;
    pass = colon1 + 1;

    // 1.3. Split host:port (using strrchr in case host is an IPv6 address)
    char *colon2 = strrchr(host, ':');
    if (colon2) {
        *colon2 = '\0';
        port = colon2 + 1;
    }

    printf("Connecting to %s on port %s as user '%s'...\n", host, port, user);

    // 2. CONNECT AND INITIALIZE

    // 2.1 Set up TLS context
    SSL_CTX *ssl_ctx = NULL;
    SSL *ssl = NULL;
    tls_init();

    // 2.2.1 Connect to FTP server
    int fd = tcp_connect(host, port);
    if (fd < 0) {
        perror("connect");
        return 1;
    }

    // 2.2.2 Set socket timeouts
    struct timeval timeout;
    timeout.tv_sec = 30;  // 30 second timeout
    timeout.tv_usec = 0;
    
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
        perror("setsockopt SO_RCVTIMEO");
        close(fd);
        return 1;
    }
    
    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
        perror("setsockopt SO_SNDTIMEO");
        close(fd);
        return 1;
    }

    // 2.3 Set up control I/O context
    io_t control_io = {
        .ctx = (void *)(long)fd, 
        .read = io_recv,
        .write = io_send
    };

    // 2.4 Set up data I/O context
    io_t data_io;

    ftp_response_t resp;    

    // 3. FTP HANDSHAKE
    // 3.1 Read banner
    if (ftp_read_response(&control_io, &resp) < 0) {
        fprintf(stderr, "failed to read banner\n");
        goto out;
    }

    if (resp.code != 220) {
        fprintf(stderr, "unexpected banner code %d\n", resp.code);
        goto out;
    }

    // 3.2 Attempt AUTH TLS (expected to fail or succeed)
    if (cmd_auth(&control_io, &resp) < 0) {
        fprintf(stderr, "AUTH command failed\n");
        goto out;
    }

    // 3.3 Only proceed with TLS if the server said 234
    if (resp.code == 234) {
        printf("Negotiating TLS...\n");
        
        // Initialize SSL context and SSL object
        ssl_ctx = SSL_CTX_new(TLS_client_method());
        ssl = SSL_new(ssl_ctx);
        SSL_set_fd(ssl, fd);

        // Set default verify paths and verification mode
        SSL_CTX_set_default_verify_paths(ssl_ctx);
        SSL_CTX_set_verify(ssl_ctx, SSL_VERIFY_PEER, NULL);

        if (!ssl_ctx) {
            fprintf(stderr, "SSL_CTX_new failed\n");
            goto out;
        }

        if (!ssl) {
            fprintf(stderr, "SSL_new failed\n");
            goto out;

        }   
        
        // Perform TLS handshake
        if (SSL_connect(ssl) <= 0) {
            fprintf(stderr, "TLS handshake failed\n");
            ERR_print_errors_fp(stderr);
            goto out;
        }        
        
        // Switch I/O context to use SSL functions
        control_io.ctx = ssl;
        control_io.read = io_ssl_read;
        control_io.write = io_ssl_write;
        
        printf("TLS connection established.\n");

    } else {
        printf("Server refused TLS (code %d). Proceeding in plaintext.\n", resp.code);
        // Note: io.ctx remains &fd, and functions remain io_recv/io_send
    }

    /* 4. LOGIN SEQUENCE */
    if (cmd_user(&control_io, &resp, user) < 0) goto out;
    
    // 331 is the standard "Password required" response
    if (resp.code == 331) {
        if (cmd_pass(&control_io, &resp, pass) < 0) goto out;
    }

    if (resp.code != 230) {
        fprintf(stderr, "Login failed (code %d)\n", resp.code);
        goto out;
    }

    /* 5. DATA CHANNEL PREP */
    // Set transfer to Binary mode
    if (cmd_type_i(&control_io, &resp) < 0 || resp.code != 200) {
        fprintf(stderr, "Failed to set TYPE I\n");
        goto out;
    }

    // Secure the data channel
    if (ssl) {
        if (cmd_pbsz(&control_io, &resp) < 0 || resp.code != 200) goto out;
        if (cmd_prot_p(&control_io, &resp) < 0 || resp.code != 200) {
            fprintf(stderr, "Server refused to secure data channel\n");
            goto out;
        }
    }

    /* 6. SET PASSIVE MODE */
    if (cmd_pasv(&control_io, &resp) < 0) {
        fprintf(stderr, "PASV command failed\n");
        goto out;
    }

    // Parse PASV response to get data connection details
    char data_host[64];
    char data_port[16];
    int h1, h2, h3, h4, p1, p2;
    char *start = strchr(resp.line, '(');
    if (start && sscanf(start, "(%d,%d,%d,%d,%d,%d)", &h1, &h2, &h3, &h4, &p1, &p2) == 6) {

        snprintf(data_host, sizeof(data_host), "%d.%d.%d.%d", h1, h2, h3, h4);
        snprintf(data_port, sizeof(data_port), "%d", (p1 * 256) + p2);

        printf("Data connection target: %s:%s\n", data_host, data_port);
    } else {
        fprintf(stderr, "Failed to parse PASV response\n");
        goto out;
    }

    /* 7. OPEN DATA CHANNEL WITH FALLBACK */
    int data_fd = establish_data_io(data_host, data_port, &data_io);
    
    if (data_fd < 0) {
        printf("Direct connection to %s failed. Retrying with control host %s...\n", data_host, host);
        data_fd = establish_data_io(host, data_port, &data_io);
    }

    if (data_fd < 0) {
        fprintf(stderr, "Data connection failed entirely.\n");
        goto out;
    }

    /* 8. EXECUTE LIST */
    // Send command on CONTROL channel FIRST
    if (cmd_list(&control_io, &resp) < 0 || resp.code >= 400) {
        close(data_fd);
        goto out;
    }

    // NOW upgrade data channel to TLS if needed
    if (ssl_ctx) {
        if (upgrade_data_to_tls(&data_io, data_fd, ssl_ctx) < 0) {
            fprintf(stderr, "Failed to upgrade data channel to TLS\n");
            close(data_fd);
            goto out;
        }
    }

    // Read the actual stream from the DATA channel
    char list_buf[FTP_BUFSZ];
    ssize_t n;
    while ((n = read_line(&data_io, list_buf, sizeof(list_buf))) > 0) {
        printf("%s", list_buf); // Print each line of the file list
    }

    // 9. CLEAN UP
    // Free SSL object if data channel was encrypted
    if (ssl_ctx && data_io.ctx != (void *)(long)data_fd) {
        SSL_free((SSL *)data_io.ctx);
    }
    close(data_fd); // Close the ephemeral data socket

    // Read final "226 Transfer complete" from the CONTROL channel
    ftp_read_response(&control_io, &resp);

    /* 10. VERIFY WITH NOOP */
    // Send NOOP over TLS
    if (cmd_noop(&control_io, &resp) < 0) {
        fprintf(stderr, "NOOP failed over TLS\n");
        goto out;
    }
    // Expecting 200 OK
    if (resp.code != 200) {
        fprintf(stderr, "Unexpected NOOP response %d\n", resp.code);
        goto out;
    }
    
out:
    if (ssl)
        SSL_free(ssl);

    if (ssl_ctx)
        SSL_CTX_free(ssl_ctx);

    tls_cleanup();
    close(fd);
    return 0;
}