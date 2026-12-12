#include "player2_input.h"
#include "mfl_tier2.h"

enum { LOCAL_CONTROLLER_COUNT = 4, TWO_HUMAN_SLOTS = 3 };

int mfl_player2_controller(const struct PlayerSlot *slots, unsigned int human_slots,
                           int app_state, int race_phase)
{
    int first = slots[0].controller;
    int second = slots[1].controller;

    if (human_slots != TWO_HUMAN_SLOTS || first < 0 || first >= LOCAL_CONTROLLER_COUNT ||
        second < 0 || second >= LOCAL_CONTROLLER_COUNT || first == second)
        return -1;
    if ((app_state != APP_STATE_RACE && app_state != APP_STATE_RACE_START) ||
        (race_phase != RACE_PHASE_COUNTDOWN && race_phase != RACE_PHASE_RACING))
        return -1;
    return second;
}

void mfl_player2_apply(struct PlayerInput *input, const MflInputSample *sample, int mirror)
{
    unsigned char left = sample->steering < 0 ? (unsigned char)-sample->steering : 0;
    unsigned char right = sample->steering > 0 ? (unsigned char)sample->steering : 0;

    input->left = mirror ? right : left;
    input->right = mirror ? left : right;
    input->up = 0;
    input->down = 0;
    input->direction_flags[0] = left ? 255 : 0;
    input->direction_flags[1] = right ? 255 : 0;
    input->direction_flags[2] = 0;
    input->direction_flags[3] = 0;
    input->analog_x = (float)sample->steering / 255.0f;
    input->analog_y = 0;
    input->accelerate = (unsigned char)sample->throttle;
    input->brake = (unsigned char)sample->brake;
    input->fire = sample->buttons & MFL_INPUT_FIRE ? 255 : 0;
    input->fire_copy = input->fire;
    input->drop = sample->buttons & MFL_INPUT_DROP ? 255 : 0;
    input->insult = sample->buttons & MFL_INPUT_TAUNT ? 255 : 0;
}
