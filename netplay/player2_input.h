#ifndef MFL_PLAYER2_INPUT_H
#define MFL_PLAYER2_INPUT_H

#include "input_sample.h"

struct PlayerInput;
struct PlayerSlot;

/* The prototype owns the second human slot in a two-human race. */
int mfl_player2_controller(const struct PlayerSlot *slots, unsigned int human_slots,
                           int app_state, int race_phase);

/* The caller keeps the previous frame's record and supplies a neutral sample on timeout. */
void mfl_player2_apply(struct PlayerInput *input, const MflInputSample *sample, int mirror);

#endif
