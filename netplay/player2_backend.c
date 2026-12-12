#include "loopback_input.h"
#include "player2_input.h"
#include "../tools/netplay/player2_backend.h"
#include "mfl_types.h"

__declspec(dllexport) int __cdecl mfl_player2_tick_v1(unsigned short port,
    const struct PlayerSlot *slots, unsigned int humans, int app_state, int race_phase,
    struct PlayerInput *inputs, int mirror)
{
    static MflLoopbackInput receiver;
    static int socket_state;
    MflInputSample sample;
    int controller = mfl_player2_controller(slots, humans, app_state, race_phase);

    if (controller < 0) {
        if (socket_state > 0)
            mfl_loopback_input_close(&receiver);
        socket_state = 0;
        return 0;
    }

    if (socket_state == 0)
        socket_state = mfl_loopback_input_open(&receiver, port) ? 1 : -1;
    if (socket_state < 0)
        return -1;

    if (mfl_loopback_input_poll(&receiver, &sample)) {
        mfl_player2_apply(&inputs[controller], &sample, mirror);
        return 2;
    }
    mfl_player2_apply(&inputs[controller], &sample, mirror);
    return 1;
}
