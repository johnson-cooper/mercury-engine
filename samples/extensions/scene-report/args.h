/* UTF-8 arguments and file names. A plain C program on Windows gets neither.
   Include this, and write `static int run(int argc, char **argv)` instead of main. */
#include <stdio.h>
#include <stdlib.h>

static int run(int argc, char **argv);

#ifdef _WIN32
#include <windows.h>

static FILE *open_file(const char *path, const char *mode)
{
    wchar_t wide[4096], how[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 4096) || !MultiByteToWideChar(CP_UTF8, 0, mode, -1, how, 8))
        return NULL;
    return _wfopen(wide, how);
}

int wmain(int argc, wchar_t **wide)
{
    char **argv = calloc(argc + 1, sizeof *argv);
    int i;
    if (!argv) return 1;
    for (i = 0; i < argc; i++) {
        int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, NULL, 0, NULL, NULL);
        argv[i] = malloc(size);
        if (!argv[i]) return 1;
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, argv[i], size, NULL, NULL);
    }
    return run(argc, argv);
}
#else
#define open_file fopen
int main(int argc, char **argv) { return run(argc, argv); }
#endif

/* The whole file, with a zero byte after it, or NULL. */
static unsigned char *read_file(const char *path, size_t *size)
{
    FILE *file = open_file(path, "rb");
    unsigned char *data = NULL;
    long length;
    if (!file) return NULL;
    if (!fseek(file, 0, SEEK_END) && (length = ftell(file)) >= 0 && length <= 64 * 1024 * 1024 && !fseek(file, 0, SEEK_SET) &&
        (data = malloc((size_t)length + 1)) != NULL) {
        if (fread(data, 1, (size_t)length, file) == (size_t)length) {
            data[length] = 0;
            *size = (size_t)length;
        } else {
            free(data);
            data = NULL;
        }
    }
    fclose(file);
    return data;
}
