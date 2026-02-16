#include "autocomplete.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <readline/readline.h>
#include <readline/history.h>

/* Global cache for filenames */
static char *cached_files[256];
static int num_cached = 0;

/* Forward declarations for readline */
static char *filename_generator(const char *text, int state);
static char **filename_completion(const char *text, int start, int end);

/* Initialize autocomplete system */
void autocomplete_init(void) {
    // Set up readline completion function
    rl_attempted_completion_function = filename_completion;
    
    // Tell readline about quote characters for filenames with spaces
    rl_completer_quote_characters = "\"'";
    
    // Enable history
    using_history();
    
    // Initialize cache
    num_cached = 0;
    for (int i = 0; i < 256; i++) {
        cached_files[i] = NULL;
    }
}

/* Clean up autocomplete resources */
void autocomplete_cleanup(void) {
    autocomplete_clear_cache();
}

/* Clear the filename cache */
void autocomplete_clear_cache(void) {
    for (int i = 0; i < num_cached; i++) {
        if (cached_files[i]) {
            free(cached_files[i]);
            cached_files[i] = NULL;
        }
    }
    num_cached = 0;
}

/* Parse LIST output and extract all filenames */
void autocomplete_cache_filenames(const char *list_output) {
    // Clear old cache
    autocomplete_clear_cache();
    
    if (!list_output) return;
    
    // Make a copy to work with
    char *buf = strdup(list_output);
    if (!buf) return;
    
    // PASS 1: Find minimum field count across all lines
    int min_fields = 999;
    char *buf_copy = strdup(buf);
    
    char *line = strtok(buf_copy, "\n");
    while (line) {
        // Skip empty lines
        if (line[0] == '\0') {
            line = strtok(NULL, "\n");
            continue;
        }
        
        // Skip lines that don't look like file entries
        // Unix: starts with file type + permission bit (e.g., "dr", "-r", "lr")
        // DOS: starts with two digits (e.g., "01", "12")
        int is_unix = (line[0] == '-' || line[0] == 'd' || line[0] == 'l' || 
                       line[0] == 'b' || line[0] == 'c' || line[0] == 'p' || line[0] == 's') &&
                      (line[1] == 'r' || line[1] == '-');
        int is_dos = isdigit(line[0]) && isdigit(line[1]);
        
        if (!is_unix && !is_dos) {
            line = strtok(NULL, "\n");
            continue;
        }
                
        // Count fields in this line
        const char *p = line;
        int field_count = 0;
        
        while (*p) {
            // Skip whitespace
            while (*p && isspace(*p)) p++;
            if (*p == '\0') break;
            
            // Found a field
            field_count++;
            
            // Skip the field
            while (*p && !isspace(*p)) p++;
        }
        
        if (field_count > 0 && field_count < min_fields) {
            min_fields = field_count;
        }
        
        line = strtok(NULL, "\n");
    }
    free(buf_copy);
    
    if (min_fields == 999 || min_fields < 2) {
        free(buf);
        return;  // No valid data
    }
    
    // PASS 2: Extract filenames (everything after field min_fields-1)
    int fields_to_skip = min_fields - 1;
    
    line = strtok(buf, "\n");
    while (line && num_cached < 256) {
        if (line[0] == '\0') {
            line = strtok(NULL, "\n");
            continue;
        }
        
        // Same filtering as pass 1
        int is_unix = (line[0] == '-' || line[0] == 'd' || line[0] == 'l' || 
                       line[0] == 'b' || line[0] == 'c' || line[0] == 'p' || line[0] == 's') &&
                      (line[1] == 'r' || line[1] == '-');
        int is_dos = isdigit(line[0]) && isdigit(line[1]);
        
        if (!is_unix && !is_dos) {
            line = strtok(NULL, "\n");
            continue;
        }
        
        // Skip the metadata fields
        const char *p = line;
        for (int i = 0; i < fields_to_skip; i++) {
            while (*p && isspace(*p)) p++;
            while (*p && !isspace(*p)) p++;
        }
        
        // Skip whitespace before filename
        while (*p && isspace(*p)) p++;
        
        if (*p == '\0') {
            line = strtok(NULL, "\n");
            continue;
        }
        
        // Extract filename (everything remaining)
        const char *filename_start = p;
        const char *filename_end = p + strlen(p);
        
        while (filename_end > filename_start && isspace(*(filename_end - 1))) {
            filename_end--;
        }
        
        size_t len = filename_end - filename_start;
        if (len > 0) {
            char *filename = malloc(len + 1);
            if (filename) {
                strncpy(filename, filename_start, len);
                filename[len] = '\0';
                
                // Filter out . and ..
                if (strcmp(filename, ".") != 0 && strcmp(filename, "..") != 0) {
                    cached_files[num_cached++] = filename;
                } else {
                    free(filename);
                }
            }
        }
        
        line = strtok(NULL, "\n");
    }
    
    free(buf);
}

/* Readline generator function for filename completion */
static char *filename_generator(const char *text, int state) {
    static int list_index, len;
    
    // Initialize on first call
    if (!state) {
        list_index = 0;
        len = strlen(text);
    }
    
    // Return next matching filename
    while (list_index < num_cached) {
        char *name = cached_files[list_index++];
        if (strncmp(name, text, len) == 0) {
            return strdup(name);
        }
    }
    
    return NULL;
}

/* Readline completion function - only complete after command */
static char **filename_completion(const char *text, int start, int end) {
    (void)end;
    
    // Only complete if we're not at the start (i.e., after a command)
    if (start > 0) {
        return rl_completion_matches(text, filename_generator);
    }
    
    // Don't complete commands, return NULL to use default
    return NULL;
}