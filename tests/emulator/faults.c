// Test ELF only. Makes PAK reads fail through GNU ld --wrap: P2E_FAIL_READS of
// them, starting with the third, which is inside the resident part or a group.
#include <errno.h>
#include <sys/types.h>

ssize_t __real_read(int, void *, size_t);
ssize_t __wrap_read(int, void *, size_t);

ssize_t __wrap_read(int fd, void *data, size_t bytes)
{
    static int calls, failed;
    if (++calls >= 3 && failed < P2E_FAIL_READS) {
        ++failed;
        errno = EIO;
        return -1;
    }
    return __real_read(fd, data, bytes);
}
