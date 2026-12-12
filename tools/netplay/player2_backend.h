#ifndef MFL_PLAYER2_BACKEND_H
#define MFL_PLAYER2_BACKEND_H

struct PlayerInput;
struct PlayerSlot;

/* Process-local ABI. The socket protocol only contains explicit sample fields. */
typedef int (__cdecl *MflPlayer2Tick)(unsigned short port, const struct PlayerSlot *slots,
                                     unsigned int humans, int app_state, int race_phase,
                                     struct PlayerInput *inputs, int mirror);
#define MFL_PLAYER2_ENTRY "mfl_player2_tick_v1"

#endif
