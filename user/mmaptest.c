#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

#define PAGE 4096

char buf[PAGE];

int
main(void)
{
    int fd;

    char *p;

    unlink("mapfile");

    fd = open("mapfile", O_CREATE | O_RDWR);

    if (fd < 0)
        exit(1);

    memset(buf, 'A', PAGE);

    if (write(fd, buf, PAGE) != PAGE)
        exit(1);

    p = mmap(0,
             PAGE,
             PROT_READ | PROT_WRITE,
             MAP_SHARED,
             fd,
             0);

    if (p == MAP_FAILED) {

        printf("mmap failed\n");

        exit(1);
    }

    if (p[0] != 'A')
        exit(1);

    printf("Lazy page loaded successfully\n");

    p[0] = 'B';

    if (munmap(p, PAGE) < 0)
        exit(1);

    close(fd);

    fd = open("mapfile", O_RDWR);

    if (fd < 0 ||
        read(fd, buf, PAGE) != PAGE ||
        buf[0] != 'B') {

        printf("Shared write-back failed\n");

        exit(1);
    }

    printf("MAP_SHARED test passed\n");

    p = mmap(0,
             PAGE,
             PROT_READ | PROT_WRITE,
             MAP_PRIVATE,
             fd,
             0);

    if (p == MAP_FAILED)
        exit(1);

    p[0] = 'C';

    if (munmap(p, PAGE) < 0)
        exit(1);

    close(fd);

    fd = open("mapfile", O_RDONLY);

    if (fd < 0 ||
        read(fd, buf, PAGE) != PAGE ||
        buf[0] != 'B') {

        printf("Private mapping test failed\n");

        exit(1);
    }

    close(fd);

    unlink("mapfile");

    printf("MAP_PRIVATE test passed\n");

    printf("Memory mapping test passed\n");

    exit(0);
}
