#ifndef MFL_LOOPBACK_INPUT_H
#define MFL_LOOPBACK_INPUT_H

#include <stdint.h>
#include <winsock2.h>

#include "input_sample.h"

enum { MFL_INPUT_STALE_MS = 250 };

typedef struct {
    SOCKET socket_handle;
    MflInputSample sample;
    uint32_t session;
    uint32_t sequence;
    uint32_t received_at;
    uint16_t peer_port;
    uint16_t local_port;
} MflLoopbackInput;

/* Open a private IPv4 loopback receiver. Port zero selects an available port. */
int mfl_loopback_input_open(MflLoopbackInput *input, uint16_t port);
void mfl_loopback_input_close(MflLoopbackInput *input);

/* Poll from one thread. A return of zero writes a neutral sample. */
int mfl_loopback_input_poll(MflLoopbackInput *input, MflInputSample *sample);

#endif
