#include "randombytes.h"

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <unistd.h>

int randombytes(unsigned char *out, size_t outlen)
{
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) {
        return -1;
    }

    while (outlen > 0) {
        ssize_t got = read(fd, out, outlen);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            close(fd);
            return -1;
        }
        if (got == 0) {
            close(fd);
            return -1;
        }
        out += (size_t)got;
        outlen -= (size_t)got;
    }

    close(fd);
    return 0;
}
