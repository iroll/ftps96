#include "local_commands.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>

extern long rest_position;

/* LCWD - Change local working directory */
int cmd_lcwd(io_t *io, ftp_response_t *resp, const char *path) {
    (void)io;
    (void)resp;
    
    if (!path || strlen(path) == 0) {
        printf("LCWD requires a path\n");
        return -1;
    }
    
    if (chdir(path) < 0) {
        perror("LCWD failed");
        return -1;
    }
    
    printf("Local directory changed to: %s\n", path);
    return 0;
}

/* LPWD - Print local working directory */
int cmd_lpwd(io_t *io, ftp_response_t *resp, const char *arg) {
    (void)io;
    (void)resp;
    (void)arg;
    
    char cwd[1024];
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        perror("LPWD failed");
        return -1;
    }
    
    printf("Local directory: %s\n", cwd);
    return 0;
}

/* LMKD - Make local directory */
int cmd_lmkd(io_t *io, ftp_response_t *resp, const char *path) {
    (void)io;
    (void)resp;
    
    if (!path || strlen(path) == 0) {
        printf("LMKD requires a directory name\n");
        return -1;
    }
    
    if (mkdir(path, 0755) < 0) {
        perror("LMKD failed");
        return -1;
    }
    
    printf("Local directory created: %s\n", path);
    return 0;
}

/* LRMD - Remove local directory */
int cmd_lrmd(io_t *io, ftp_response_t *resp, const char *path) {
    (void)io;
    (void)resp;
    
    if (!path || strlen(path) == 0) {
        printf("LRMD requires a directory name\n");
        return -1;
    }
    
    if (rmdir(path) < 0) {
        perror("LRMD failed");
        return -1;
    }
    
    printf("Local directory removed: %s\n", path);
    return 0;
}

/* LLIST - List local directory */
int cmd_llist(io_t *io, ftp_response_t *resp, const char *arg) {
    (void)io;
    (void)resp;
    
    const char *path = (arg && strlen(arg) > 0) ? arg : ".";
    
    DIR *dir = opendir(path);
    if (!dir) {
        perror("LLIST failed");
        return -1;
    }
    
    struct dirent *entry;
    struct stat st;
    char full_path[1024];
    
    printf("Local directory listing: %s\n", path);
    
    while ((entry = readdir(dir)) != NULL) {
        // Build full path for stat
        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);
        
        if (stat(full_path, &st) == 0) {
            // Simple format: [d/-] size name
            char type = S_ISDIR(st.st_mode) ? 'd' : '-';
            printf("%c %10ld  %s\n", type, (long)st.st_size, entry->d_name);
        } else {
            // stat failed, just show the name
            printf("? %10s  %s\n", "?", entry->d_name);
        }
    }
    
    closedir(dir);
    return 0;
}

/* LSIZE - Determine size of local file */
int cmd_lsize(io_t *io, ftp_response_t *resp, const char *filename) {
    (void)io;
    (void)resp;
    
    if (!filename || strlen(filename) == 0) {
        printf("LSIZE requires a filename\n");
        return -1;
    }
    
    struct stat st;
    if (stat(filename, &st) < 0) {
        perror("LSIZE failed");
        return -1;
    }
    
    printf("%ld\n", (long)st.st_size);
    rest_position = (long)st.st_size;
    return 0;
}