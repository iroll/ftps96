#ifndef LOCAL_COMMANDS_H
#define LOCAL_COMMANDS_H

#include "ftp_commands.h"

/* LOCAL FILESYSTEM COMMANDS */
int cmd_lcwd(io_t *io, ftp_response_t *resp, const char *path);
int cmd_lpwd(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_lmkd(io_t *io, ftp_response_t *resp, const char *path);
int cmd_lrmd(io_t *io, ftp_response_t *resp, const char *path);
int cmd_llist(io_t *io, ftp_response_t *resp, const char *arg);
int cmd_lsize(io_t *io, ftp_response_t *resp, const char *filename);

#endif /* LOCAL_COMMANDS_H */