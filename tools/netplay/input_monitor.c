#include "../../netplay/loopback_input.h"

#include <stdio.h>

int main(void)
{
    MflLoopbackInput input;
    char command[16];

    if (!mfl_loopback_input_open(&input, 0)) {
        fputs("Could not open the loopback receiver.\n", stderr);
        return 1;
    }
    printf("port %u\n", (unsigned int)input.local_port);
    fflush(stdout);

    while (fgets(command, sizeof(command), stdin) && command[0] != 'q') {
        MflInputSample sample;
        int active = mfl_loopback_input_poll(&input, &sample);
        printf("%d %d %u %u %u\n", active, sample.steering,
               sample.throttle, sample.brake, sample.buttons);
        fflush(stdout);
    }

    mfl_loopback_input_close(&input);
    return 0;
}
