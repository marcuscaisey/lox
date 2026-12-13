#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "memory.h"
#include "vm.h"

// Runs the REPL until the user exits and returns an appropriate exit status.
static int run_repl(void)
{
    vm vm;
    vm_init(&vm);

    printf("Welcome to the Lox REPL. Press Ctrl-D to exit.\n");
    while (true) {
        printf(">>> ");
        char line[1024];
        if (fgets(line, sizeof(line), stdin) == NULL)
            break;
        vm_interpret(&vm, line);
    }

    vm_deinit(&vm);

    if (ferror(stdin)) {
        fprintf(stderr, "clox: reading from stdin: %s\n", strerror(errno));
        return 1;
    }
    return 0;
}

// Reads `filename` and returns its contents. If the operation fails, `NULL` is returned and the
// global variable `errno` is set to indicate the error.
static char *read_file(const char *filename)
{
    FILE *file = fopen(filename, "rb");
    if (file == NULL)
        return NULL;
    if (fseek(file, 0, SEEK_END))
        goto out_close_file;
    long file_size = ftell(file);
    if (file_size == -1)
        goto out_close_file;
    if (fseek(file, 0, SEEK_SET))
        goto out_close_file;
    char *file_contents = xmalloc(file_size + 1);
    size_t bytes_read = fread(file_contents, sizeof(*file_contents), file_size, file);
    if (ferror(file))
        goto out_free_file_contents;
    fclose(file);
    file_contents[bytes_read] = '\0';
    return file_contents;

out_free_file_contents:
    free(file_contents);
out_close_file:
    fclose(file);
    return NULL;
}

// Runs `filename` and returns an appropriate exit status.
static int run_file(const char *filename)
{
    vm vm;
    vm_init(&vm);

    char *source = read_file(filename);
    if (source == NULL) {
        fprintf(stderr, "clox: reading %s: %s\n", filename, strerror(errno));
        return 1;
    }

    bool success = vm_interpret(&vm, source);

    vm_deinit(&vm);
    free(source);

    return success ? 0 : 1;
}

int main(int argc, char *argv[])
{
    switch (argc) {
    case 1:
        return run_repl();
    case 2: {
        char *filename = argv[1];
        return run_file(filename);
    }
    default:
        fprintf(stderr, "Usage: clox [<script>]\n");
        return 2;
    }
}

#ifdef CLOX_ASAN_DEFAULTS
__attribute__((used)) const char *__asan_default_options(void)
{
    return CLOX_ASAN_DEFAULTS;
}
#endif

#ifdef CLOX_UBSAN_DEFAULTS
__attribute__((used)) const char *__ubsan_default_options(void)
{
    return CLOX_UBSAN_DEFAULTS;
}
#endif
