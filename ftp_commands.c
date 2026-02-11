#include "ftp_commands.h"
#include "local_commands.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

extern long rest_position;

/**********
/ FTP PROTOCOL FUNCTIONS
**********/

// FTP READ RESPONSE

int ftp_read_response(io_t *io, ftp_response_t *resp, const char *arg) {
    (void)arg;
    char buf[FTP_BUFSZ];
    int code = -1;
    int multiline = 0;

    while (1) {
        if (read_line(io, buf, sizeof(buf)) <= 0)
            return -1;

        // 0. Echo server response
        printf("< %s", buf);

        // 1. Initial line: parse the status code
        if (code < 0) {
            if (strlen(buf) < 4 ||
                !isdigit(buf[0]) || !isdigit(buf[1]) || !isdigit(buf[2]) ||
                (buf[3] != '-' && buf[3] != ' ')) {
                fprintf(stderr, "invalid FTP response: %s", buf);
                return -1;
}

            code = atoi(buf);
            // RFC 959: Multiline starts with 'Code-'
            multiline = (buf[3] == '-');
        }

        /* 2. End condition: 
         * For single-line: exit immediately
         * For multiline: must match the original code AND have a space at index 3
         */
        if (!multiline) {
            resp->code = code;
            strncpy(resp->line, buf, sizeof(resp->line) - 1);
            resp->line[sizeof(resp->line) - 1] = '\0';
            return 0;
        }
        
        // Check if this is the final line of a multiline response
        if (buf[3] == ' ' && atoi(buf) == code) {
            resp->code = code;
            strncpy(resp->line, buf, sizeof(resp->line) - 1);
            resp->line[sizeof(resp->line) - 1] = '\0';
            return 0;
        }
    }
}

// FTP COMMAND SEND

int ftp_send_cmd(io_t *io, const char *cmd, const char *arg) {
    (void)arg;
    return io->write(io->ctx, cmd, strlen(cmd));
}

/**********
/ CONTROL FUNCTIONS
**********/

/* not exposed to user */
// AUTH
int cmd_auth(io_t *io, ftp_response_t *resp, const char *arg) {
    (void)arg;
    if (ftp_send_cmd(io, "AUTH TLS\r\n", NULL) < 0) return -1;
    printf("> AUTH TLS\n");
    return ftp_read_response(io, resp, arg);
}

// USER
int cmd_user(io_t *io, ftp_response_t *resp, const char *user) {
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "USER %s\r\n", user);
    
    if (ftp_send_cmd(io, buf, NULL) < 0) return -1;
    printf("> USER %s\n", user); // Direct visibility
    
    return ftp_read_response(io, resp, user);
}

// PASS
int cmd_pass(io_t *io, ftp_response_t *resp, const char *pass) {
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "PASS %s\r\n", pass);
    
    if (ftp_send_cmd(io, buf, NULL) < 0) return -1;
    printf("> PASS %s\n", pass); // Direct visibility
    
    return ftp_read_response(io, resp, pass);
}

// TYPE I - Switch to Binary (Image) mode
int cmd_type_i(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "TYPE I\r\n", NULL) < 0) return -1;
    printf("> TYPE I\n");
    return ftp_read_response(io, resp, arg);
}

// STRU F - Set File Structure to File (no internal record structure)
int cmd_stru(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "STRU F\r\n", NULL) < 0) return -1;
    printf("> STRU F\n");
    return ftp_read_response(io, resp, arg);
}

// MODE S - Set Transfer Mode to Stream
int cmd_mode(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "MODE S\r\n", NULL) < 0) return -1;
    printf("> MODE S\n");
    return ftp_read_response(io, resp, arg);
}

// PBSZ 0 - Protection Buffer Size (Required before PROT)
int cmd_pbsz(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "PBSZ 0\r\n", NULL) < 0) return -1;
    printf("> PBSZ 0\n");
    return ftp_read_response(io, resp, arg);
}

// PROT P - Protection Level Private (Encrypts the Data Channel)
int cmd_prot_p(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "PROT P\r\n", NULL) < 0) return -1;
    printf("> PROT P\n");
    return ftp_read_response(io, resp, arg);
}

// PASV - Enter Passive Mode
int cmd_pasv(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "PASV\r\n", NULL) < 0) return -1;
    printf("> PASV\n");
    return ftp_read_response(io, resp, arg);
}

/* exposed to user */
// CDUP - Change to Parent Directory
int cmd_cdup(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "CDUP\r\n", NULL) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// CWD - Change Working Directory
int cmd_cwd(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("CWD requires a path\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "CWD %s\r\n", arg);
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// DELE - Delete a file on the server
int cmd_dele(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("DELE requires a filename\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "DELE %s\r\n", arg);
    
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// MKD - Make Directory
int cmd_mkd(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("MKD requires a directory name\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "MKD %s\r\n", arg);
    
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// RMD - Remove Directory
int cmd_rmd(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("RMD requires a directory name\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "RMD %s\r\n", arg);
    
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// PWD - Print working directory
int cmd_pwd(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "PWD\r\n", NULL) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// RNFR - Rename From
int cmd_rnfr(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("RNFR requires the current filename\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "RNFR %s\r\n", arg);
    
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// RNTO - Rename To
int cmd_rnto(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("RNTO requires the new filename\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "RNTO %s\r\n", arg);
    
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// NOOP 
int cmd_noop(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "NOOP\r\n", NULL) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// SIZE - Get file size
int cmd_size(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("SIZE requires a filename\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "SIZE %s\r\n", arg);
    
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// SYST - Get system type
int cmd_syst(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "SYST\r\n", NULL) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// FEAT - Get list of features supported by the server
int cmd_feat(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "FEAT\r\n", NULL) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// HELP - Get help information from the server
int cmd_help(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "HELP\r\n", NULL) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

/**********
/ DATA FUNCTIONS
**********/

// LIST - Request directory listing
int cmd_list(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "LIST\r\n", NULL) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// RETR - Retrieve a file from the server
int cmd_retr(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("RETR requires a filename\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "RETR %s\r\n", arg);
    
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

// REST - Resume download (wrapper: LSIZE locally, REST to server, sets rest_position)
int cmd_rest(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("REST requires a local filename\n");
        return -1;
    }
    
    // Get local file size
    if (cmd_lsize(io, resp, arg) < 0 || rest_position <= 0) {
        printf("Cannot resume - local file not found or empty\n");
        return -1;
    }
    
    // Send REST command to server with the position
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "REST %ld\r\n", rest_position);
    
    if (ftp_send_cmd(io, buf, NULL) < 0) return -1;
    return ftp_read_response(io, resp, NULL);
}

// STOR - Store a local file onto the server
int cmd_stor(io_t *io, ftp_response_t *resp, const char *arg) {
    if (!arg || strlen(arg) == 0) {
        printf("STOR requires a local filename\n");
        return -1;
    }
    char buf[FTP_BUFSZ];
    snprintf(buf, sizeof(buf), "STOR %s\r\n", arg);
    
    if (ftp_send_cmd(io, buf, arg) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

/**********
/ SPECIAL FUNCTIONS
**********/

// QUIT - Close connection gracefully
int cmd_quit(io_t *io, ftp_response_t *resp, const char *arg) {
    if (ftp_send_cmd(io, "QUIT\r\n", NULL) < 0) return -1;
    return ftp_read_response(io, resp, arg);
}

