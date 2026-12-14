#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "user/user.h"

int
main(void)
{
    int fd;

    char buf[32];

    struct stat st;

    unlink("target");
    unlink("softlink");
    unlink("link2");

    fd = open("target", O_CREATE | O_RDWR);

    if (fd < 0)
        exit(1);

    write(fd, "Hello xv6", 9);

    close(fd);

    if (symlink("target", "softlink") < 0) {

        printf("Symlink creation failed\n");

        exit(1);
    }

    if (symlink("softlink", "link2") < 0)
        exit(1);

    fd = open("link2", O_RDONLY);

    if (fd < 0) {

        printf("Symlink traversal failed\n");

        exit(1);
    }

    memset(buf, 0, sizeof(buf));

    if (read(fd, buf, 9) != 9 ||
        strcmp(buf, "Hello xv6") != 0) {

        printf("Read failed\n");

        exit(1);
    }

    printf("Read through symlink: %s\n", buf);

    close(fd);

    fd = open("softlink", O_RDONLY | O_NOFOLLOW);

    if (fd < 0 || fstat(fd, &st) < 0)
        exit(1);

    if (st.type != T_SYMLINK)
        exit(1);

    close(fd);

    unlink("link2");
    unlink("softlink");
    unlink("target");

    printf("Symbolic link test passed\n");

    exit(0);
}
