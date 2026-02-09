# FTPS96
FTPS96 is a simple FTP/FTPS client intended to provide basic RFC functions in the spirit of a client from '96 (early FTPS support) or earlier. FTPS96 is intentionally dumb and verbose, and assumes that the user takes some responsibility for their own security. For example, usage is not "over the shoulder" secure.

But that means it's lean (< 100 kb), fast, and stays out of your way. If you just need to push or pull a file from an FTP or FTPS site, FTPS96 will have you in and out before FileZilla completes its update check.

#### Usage:
ftps96 username:password@hostname:port (default port 21)

FTPS96 will attempt to negotiate encryption first, but if the server refuses it will fall back to FTP which means sending user info in the clear, so the user needs to know and trust their target with this information.

#### Supported Commands
    CDUP  change directory up
    CWD   change working directory
    DELE  delete file
    FEAT  server feature request
    HELP  server help request
    LCWD  local change working directory
    LMKD  local make directory
    LPWD  local print working directory
    LRMD  local remove directory
    LLIST local list files
    LIST  list files
    MKD   make directory
    NOOP  no-operation
    PWD   print working directory
    RMD   remove directory
    RNFR  rename from (must be followed by RNTO)
    RNTO  rename to (must be preceeded by RNFR)
    RETR  retrieve file
    SIZE  file size request
    STOR  store file
    SYST  server system identification request
    QUIT  quit

#### Features
* Standard FTP and FTP over TLS (FTPS) support
* Verbose communication with server hides nothing
* Autocomplete filenames
* Space-in-filename handling using quotes
* Arcane FTP commands and no hand-holding unix equivalents 
* Footgun security
