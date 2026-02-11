#ifndef FTP_COMMANDS_H
#define FTP_COMMANDS_H

#include "io.h"

#define FTP_BUFSZ 1024

/* FTP RESPONSE STRUCTURE */
typedef struct {
    int code;
    char line[FTP_BUFSZ];
} ftp_response_t;

/* FTP PROTOCOL FUNCTIONS */
int ftp_read_response(io_t *io, ftp_response_t *resp, const char *arg);
int ftp_send_cmd(io_t *io, const char *cmd, const char *arg);

/* CONTROL FUNCTIONS */

// not exposed to user
int cmd_auth(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_user(io_t *io, ftp_response_t *resp, const char *user);
int cmd_pass(io_t *io, ftp_response_t *resp, const char *pass);
int cmd_type_i(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_stru(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_mode(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_pbsz(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_prot_p(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_pasv(io_t *io, ftp_response_t *resp, const char *arg);

// exposed to user
int cmd_cdup(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_cwd(io_t *io, ftp_response_t *resp, const char *path);
int cmd_dele(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_feat(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_help(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_noop(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_mkd(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_pwd(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_rest(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_rmd(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_rnfr(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_rnto(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_size(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_syst(io_t *io, ftp_response_t *resp, const char *arg);

/* DATA FUNCTIONS */
int cmd_list(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_retr(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_stor(io_t *io, ftp_response_t *resp, const char *arg);

/* SPECIAL FUNCTIONS */
int cmd_quit(io_t *io, ftp_response_t *resp, const char *arg);

#endif /* FTP_COMMANDS_H */