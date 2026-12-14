#include "kernel/types.h"
#include "user/user.h"

volatile int count = 0;

void
handler(void)
{
    count++;

    printf("Alarm triggered: %d\n", count);

    sigreturn();
}

int
main(void)
{
    sigalarm(2, handler);

    int start = uptime();

    while (count < 5 && uptime() - start < 50) {
        // Consume CPU cycles.
    }

    sigalarm(0, 0);

    if (count < 5) {
        printf("Alarm test failed\n");
        exit(1);
    }

    printf("Alarm test passed\n");

    exit(0);
}
