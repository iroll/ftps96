/* FTPS 96 */
/* a minimal FTPS implementation in C in the spirit of '96*/
/* (C) 2026 Isaac Roll with MIT License */
/* github.com/iroll/ftps96 */
/* 0.9.2 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <arpa/inet.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <readline/readline.h>
#include <readline/history.h>

#define FTP_BUFSZ 1024

#include "io.h"
#include "net.h"
#include "autocomplete.h"
#include "ftp_commands.h"
#include "local_commands.h"

long rest_position = 0;

/* COMMAND DISPATCH TABLE */

typedef enum {
    CMD_CONTROL,
    CMD_DATA,
    CMD_EXIT
} cmd_type_t;

typedef struct {
    const char *name;
    cmd_type_t type;
    int (*fn)(io_t *, ftp_response_t *, const char *); 
} ftp_cmd_entry_t;

static ftp_cmd_entry_t cmd_table[] = {
    {"CDUP", CMD_CONTROL, cmd_cdup},
    {"CWD",  CMD_CONTROL, cmd_cwd},
    {"DELE", CMD_CONTROL, cmd_dele},
    {"FEAT", CMD_CONTROL, cmd_feat},
    {"HELP", CMD_CONTROL, cmd_help},
    {"MKD",  CMD_CONTROL, cmd_mkd},
    {"NOOP", CMD_CONTROL, cmd_noop},
    {"PWD",  CMD_CONTROL, cmd_pwd},
    {"RMD",  CMD_CONTROL, cmd_rmd},
    {"RNFR", CMD_CONTROL, cmd_rnfr},
    {"RNTO", CMD_CONTROL, cmd_rnto},
    {"SIZE",  CMD_CONTROL, cmd_size},
    {"SYST", CMD_CONTROL, cmd_syst},
    {"LCWD",  CMD_CONTROL, cmd_lcwd},
    {"LPWD",  CMD_CONTROL, cmd_lpwd},
    {"LMKD",  CMD_CONTROL, cmd_lmkd},
    {"LRMD",  CMD_CONTROL, cmd_lrmd},
    {"LLIST", CMD_CONTROL, cmd_llist},
    {"LSIZE",  CMD_CONTROL, cmd_lsize},
    {"LIST", CMD_DATA,    cmd_list},
    {"REST", CMD_CONTROL, cmd_rest},
    {"RETR", CMD_DATA,    cmd_retr}, 
    {"STOR", CMD_DATA,    cmd_stor},
    {"QUIT", CMD_EXIT,    cmd_quit},
    {NULL,   CMD_CONTROL, NULL}
};

/* HELPERS */

// Execute Control Command
static void exec_control_cmd(int (*cmd_fn)(io_t *, ftp_response_t *, const char *),
                                io_t *control_io, ftp_response_t *resp,
                                const char *name, 
                                const char *arg){
    if (cmd_fn(control_io, resp, arg) < 0) {
        fprintf(stderr, "%s failed\n", name);
    }
}

// Excute Data Command
static void exec_data_cmd(int (*cmd_fn)(io_t *, ftp_response_t *, const char *),
                         io_t *control_io, ftp_response_t *resp,
                         const char *arg,
                         const char *name,
                         const char *fallback_host,
                         SSL_CTX *ssl_ctx){
    io_t data_io;
    FILE *local_file = NULL;
    
    // 1. Data connection setup
    // Get fresh PASV response for this transfer
    if (cmd_pasv(control_io, resp, NULL) < 0) {
        fprintf(stderr, "PASV command failed\n");
        return;
    }
    
    // Parse PASV response
    char data_host[64];
    char data_port[16];
    int h1, h2, h3, h4, p1, p2;
    char *start = strchr(resp->line, '(');
    if (!start || sscanf(start, "(%d,%d,%d,%d,%d,%d)", &h1, &h2, &h3, &h4, &p1, &p2) != 6) {
        fprintf(stderr, "Failed to parse PASV response\n");
        return;
    }
    
    snprintf(data_host, sizeof(data_host), "%d.%d.%d.%d", h1, h2, h3, h4);
    snprintf(data_port, sizeof(data_port), "%d", (p1 * 256) + p2);
    
    // Open data channel
    int data_fd = establish_data_io(data_host, data_port, &data_io);
    
    if (data_fd < 0) {
        printf("Direct connection failed. Retrying with %s...\n", fallback_host);
        data_fd = establish_data_io(fallback_host, data_port, &data_io);
    }
    
    if (data_fd < 0) {
        fprintf(stderr, "Data connection failed.\n");
        return;
    }

    // 1. File handling
    // Open local file for writing if RETR command
    if (strcmp(name, "RETR") == 0) {
        if (rest_position > 0) {
            local_file = fopen(arg, "ab");  // Append mode for resume
            printf("Resuming download from byte %ld\n", rest_position);
        } else {
            local_file = fopen(arg, "wb");  // Write mode for new download
        }
    } else if (strcmp(name, "STOR") == 0) {
        local_file = fopen(arg, "rb");
        if (!local_file) {
            perror("Local file failed to open.");
            close(data_fd);  // Clean up the connection we just made
            return;
        }
    }

    // 2.5. Get file size for progress tracking
    long total_size = -1;
    if (strcmp(name, "RETR") == 0) {
        printf("> SIZE\n");
        if (cmd_size(control_io, resp, arg) == 0 && resp->code == 213) {
            // Parse size from response: "213 1234567"
            total_size = atol(resp->line + 4);  // Skip "213 "
        }
    } else if (strcmp(name, "STOR") == 0 && local_file) {
        // For STOR - get local file size for progress
        struct stat st;
        if (fstat(fileno(local_file), &st) == 0) {
            total_size = st.st_size;
        }
    }

    // 3. Send the command (e.g., LIST or RETR)
    if (cmd_fn(control_io, resp, arg) < 0 || resp->code >= 400) {
        if (local_file) fclose(local_file);
        close(data_fd);
        return;
    }
    
    // 4. Handle data transfer
    // Upgrade to TLS if needed
    if (ssl_ctx) {
        // We pass control_io->ctx cast as (SSL *) to share the session
        if (upgrade_data_to_tls(&data_io, data_fd, ssl_ctx, (SSL *)control_io->ctx) < 0) {
            fprintf(stderr, "Failed to upgrade data channel to TLS\n");
            close(data_fd);
            return;
        }
    }
    
    // Read data
    char buf[FTP_BUFSZ];

    // Upload logic
    if (strcmp(name, "STOR") == 0) {
        size_t bytes_read;
        while ((bytes_read = fread(buf, 1, sizeof(buf), local_file)) > 0) {
            if (data_io.write(data_io.ctx, buf, bytes_read) <= 0) {
                fprintf(stderr, "Write to data channel failed\n");
                break;
            }
        }
        printf("Upload Complete.\n");
    
// Download logic
    } else {
        // Buffer for LIST output (to cache filenames)
        char *list_buffer = NULL;
        size_t list_size = 0;
        size_t list_capacity = 0;
        
        // Progress tracking for RETR
        long bytes_downloaded = 0;
        
        ssize_t n;
        while ((n = data_io.read(data_io.ctx, buf, sizeof(buf))) > 0) {

            // RETR: write to file
            if (local_file) {
                fwrite(buf, 1, n, local_file);
                bytes_downloaded += n;
                
                // Show progress
                if (total_size > 0) {
                    double percent = (bytes_downloaded * 100.0) / total_size;
                    printf("\rDownloaded: %.1f MB / %.1f MB (%.1f%%)", 
                           bytes_downloaded / 1048576.0,
                           total_size / 1048576.0,
                           percent);
                    fflush(stdout);
                } else {
                    printf("\rDownloaded: %.1f MB", bytes_downloaded / 1048576.0);
                    fflush(stdout);
                }
            } else {
                // LIST: print to terminal
                fwrite(buf, 1, n, stdout);
                
                // Grow buffer if needed
                if (list_size + n >= list_capacity) {
                    list_capacity = (list_capacity == 0) ? 4096 : list_capacity * 2;
                    char *new_buf = realloc(list_buffer, list_capacity);
                    if (new_buf) {
                        list_buffer = new_buf;
                    }
                }
                
                // Append to buffer
                if (list_buffer && list_size + n < list_capacity) {
                    memcpy(list_buffer + list_size, buf, n);
                    list_size += n;
                }
            }
        }
        printf("\nDownload Complete.\n");
        
        // Cache filenames if this was a LIST command
        if (strcmp(name, "LIST") == 0 && list_buffer) {
            list_buffer[list_size] = '\0';  // Null terminate
            autocomplete_cache_filenames(list_buffer);
            free(list_buffer);
        }
    }
    
    // Clean up
    if (local_file) {
        fclose(local_file);
        printf("\nFile Closed.\n");
    }   

    if (ssl_ctx && data_io.ctx != (void *)(long)data_fd) {
        SSL_free((SSL *)data_io.ctx);
    }
    close(data_fd);
    
    // Read completion response
    ftp_read_response(control_io, resp, NULL);
    
    // Clear REST position after transfer
    rest_position = 0;
}

// Dispatch Command
static int dispatch_command(const char *cmd, const char *arg, io_t *control_io, ftp_response_t *resp, const char *host, SSL_CTX *ssl_ctx) {
    for (ftp_cmd_entry_t *entry = cmd_table; entry->name != NULL; entry++) {
        if (strcasecmp(cmd, entry->name) == 0) {

            if (entry->type == CMD_EXIT) {
                entry->fn(control_io, resp, arg);
                return 1; // Signal to break loop
            }
            
            if (entry->type == CMD_CONTROL) {
                exec_control_cmd(entry->fn, control_io, resp, entry->name, arg);    
            
            } else if (entry->type == CMD_DATA) {
                    exec_data_cmd(entry->fn, control_io, resp, arg, entry->name, host, ssl_ctx);
            }
            return 0;
        }
    }
    
    printf("Unknown command '%s'. Available: ", cmd);
    for (int i = 0; cmd_table[i].name != NULL; i++) {
        printf("%s%s", cmd_table[i].name, cmd_table[i + 1].name ? ", " : "");
    }
    printf("\n");
    return 0;
}

// Split Input - file name parser to handle spaces
static void split_input(char *line, char *cmd, char *arg) {
    char *p = line;
    while (*p && isspace(*p)) p++; // Skip leading space
    
    // 1. Extract Command Name
    char *c = cmd;
    char *cmd_end = cmd + 63; // Leave room for null terminator
    while (*p && !isspace(*p) && c < cmd_end) *c++ = *p++;
    *c = '\0';
    
    while (*p && isspace(*p)) p++; // Skip space between cmd and arg
    
// 2. Extract Argument (Handling Quotes)
    char *a = arg;
    char *arg_end = arg + 255; // Leave room for null terminator (if arg is 256)
    if (*p == '\'' || *p == '\"') {
        char quote = *p++; // Remember the quote type (' or ")
        while (*p && *p != quote && a < arg_end) *a++ = *p++; // Copy until closing quote
        if (*p == quote) p++; // Skip the closing quote
    } else {
        // No quotes: copy until end of line or next space
        while (*p && !isspace(*p) && *p != '\r' && *p != '\n' && a < arg_end) *a++ = *p++;
    }
    *a = '\0';
}

/* MAIN */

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
    autocomplete_init();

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

    ftp_response_t resp;    

    // 3. FTP HANDSHAKE
    // 3.1 Read banner
    if (ftp_read_response(&control_io, &resp, NULL) < 0) {
        fprintf(stderr, "failed to read banner\n");
        goto out;
    }

    if (resp.code != 220) {
        fprintf(stderr, "unexpected banner code %d\n", resp.code);
        goto out;
    }

    // 3.2 Attempt AUTH TLS (expected to fail or succeed)
    if (cmd_auth(&control_io, &resp, NULL) < 0) {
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
        printf("Server refused TLS (code %d). Session not encrypted.\n", resp.code);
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
    if (cmd_type_i(&control_io, &resp, NULL) < 0 || resp.code != 200) {
        fprintf(stderr, "Failed to set TYPE I\n");
        goto out;
    }

    // Set Structure to File 
    if (cmd_stru(&control_io, &resp, NULL) < 0 || resp.code != 200) {
        fprintf(stderr, "Failed to set STRU F\n");
        goto out;
    }

    // Set Mode to Stream 
    if (cmd_mode(&control_io, &resp, NULL) < 0 || resp.code != 200) {
        fprintf(stderr, "Failed to set MODE S\n");
        goto out;
    }

    // Secure the data channel
    if (ssl) {
        if (cmd_pbsz(&control_io, &resp, NULL) < 0 || resp.code != 200) goto out;
        if (cmd_prot_p(&control_io, &resp, NULL) < 0 || resp.code != 200) {
            fprintf(stderr, "Server refused to secure data channel\n");
            goto out;
        }
    }

    /* 6. INTERACTIVE COMMAND LOOP */
    printf("\nConnected. Enter commands:\n");
    
    char cmd_name[64], arg[256];
    while (1) {
        char *line = readline("> ");
        if (!line) break;
        
        // Add to history if non-empty
        if (line[0] != '\0') {
            add_history(line);
        }
        
        // Split input into command and argument, handling quoted arguments with spaces
        split_input(line, cmd_name, arg);
        free(line);

        // Pass the command name AND the optional argument
        if (dispatch_command(cmd_name, arg, &control_io, &resp, host, ssl_ctx)) {
            break; // QUIT was entered
        }
    }
    
    printf("Disconnecting...\n");
    autocomplete_cleanup();
    
out:
    if (ssl)
        SSL_free(ssl);

    if (ssl_ctx)
        SSL_CTX_free(ssl_ctx);

    tls_cleanup();
    close(fd);
    return 0;
}