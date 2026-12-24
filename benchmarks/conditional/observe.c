/* Only linked into the three benchmark test targets. Never log values. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

FILE *__real_fopen(const char *, const char *);
char *__real_getenv(const char *);

static void event(char kind, const char *key) {
    int saved = errno;
    if (strpbrk(key, "\t\r\n") || strlen(key) > 1024) _exit(120);
    int fd = open("/b/observed.tsv", O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0 || dprintf(fd,"%c\t%s\n",kind,key) < 0 || close(fd)) _exit(121);
    errno = saved;
}

FILE *__wrap_fopen(const char *name, const char *mode) {
    FILE *stream = __real_fopen(name, mode);
    if (mode[0] == 'r')
        event(stream ? 'R' : errno == ENOENT ? 'M' : 'X', name);
    return stream;
}

char *__wrap_getenv(const char *name) {
    static const char *const keys[] = {
        "JSON_INDENT", "JSON_COMPACT", "JSON_ENSURE_ASCII", "JSON_PRESERVE_ORDER",
        "JSON_SORT_KEYS", "JSON_REAL_PRECISION", "HASHSEED", "STRIP",
        "TEST_PARSE_CHUNKSIZE", "TEST_PARSE_DEBUG"
    };
    char *p = __real_getenv(name);
    for (size_t i=0;i<sizeof(keys)/sizeof(keys[0]);++i)
        if (!strcmp(keys[i],name)) event(p ? 'E' : 'U',name);
    return p;
}
