#ifndef AUTOCOMPLETE_H
#define AUTOCOMPLETE_H

/* Initialize autocomplete system */
void autocomplete_init(void);

/* Clean up autocomplete resources */
void autocomplete_cleanup(void);

/* Cache filenames from a LIST response buffer */
void autocomplete_cache_filenames(const char *list_output);

/* Clear the filename cache */
void autocomplete_clear_cache(void);

#endif /* AUTOCOMPLETE_H */