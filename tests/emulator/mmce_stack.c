// Test ELF only, linked with --wrap=main,--wrap=open,--wrap=boot_pak_full_path.
// PCSX2 emulates no MMCE device, so main() is handed an mmce0: argv[0] and
// every open of a file there is redirected to host:, beside the ELF. The IOP
// reset, the module stack, pads, memory card and audio are the shipping code.
#include <stdio.h>
#include <string.h>

int __real_main(int argc, char **argv);
int __wrap_main(int argc, char **argv);
int __real_open(const char *path, int flags, ...);
int __wrap_open(const char *path, int flags, ...);
const char *__wrap_boot_pak_full_path(void);

static char folder[200] = "host:";

int __wrap_main(int argc, char **argv)
{
    static char path[] = "mmce0:/P2E/game.elf";
    static char *arguments[] = {path, 0};
    if (argc > 0) {
        const char *end = argv[0];
        for (const char *p = argv[0]; *p; ++p)
            if (*p == '/' || *p == '\\' || *p == ':') end = p + 1;
        if (end != argv[0])
            snprintf(folder, sizeof folder, "%.*s", (int)(end - argv[0]), argv[0]);
    }
    return __real_main(1, arguments);
}

static const char *redirected(const char *path, char *to, size_t size)
{
    if (strncmp(path, "mmce0:/P2E/", 11)) return path;
    snprintf(to, size, "%s%s", folder, path + 11);
    return to;
}

int __wrap_open(const char *path, int flags, ...)
{
    char to[256];
    return __real_open(redirected(path, to, sizeof to), flags, 0666);
}

const char *__wrap_boot_pak_full_path(void)
{
    static char to[256];
    return redirected("mmce0:/P2E/GAME.PAK", to, sizeof to);
}
