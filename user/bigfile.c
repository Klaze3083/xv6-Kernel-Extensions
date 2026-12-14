#include "kernel/types.h"
#include "kernel/fs.h"
#include "kernel/fcntl.h"
#include "user/user.h"

char buf[BSIZE];

int
main(void)
{
    int fd;
    int i;

    unlink("bigfile.tmp");

    fd = open("bigfile.tmp", O_CREATE | O_RDWR);

    if (fd < 0) {
        printf("Cannot create file\n");
        exit(1);
    }

    for (i = 0; i < MAXFILE; i++) {

        memset(buf, 0, BSIZE);

        ((int *)buf)[0] = i;

        if (write(fd, buf, BSIZE) != BSIZE) {

            printf("Write failed at block %d\n", i);

            close(fd);

            exit(1);
        }

        if (i % 1000 == 0)
            printf("Written %d blocks\n", i);
    }

    printf("Successfully wrote %d blocks\n", i);

    close(fd);

    fd = open("bigfile.tmp", O_RDONLY);

    if (fd < 0)
        exit(1);

    for (i = 0; i < MAXFILE; i++) {

        if (read(fd, buf, BSIZE) != BSIZE ||
            ((int *)buf)[0] != i) {

            printf("Read verification failed at block %d\n", i);

            exit(1);
        }
    }

    close(fd);

    if (unlink("bigfile.tmp") < 0)
        exit(1);

    printf("Large file test passed\n");

    exit(0);
}
