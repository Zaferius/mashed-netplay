#ifndef MFL_INPUT_SAMPLE_H
#define MFL_INPUT_SAMPLE_H

enum {
    MFL_INPUT_FIRE = 1,
    MFL_INPUT_DROP = 2,
    MFL_INPUT_TAUNT = 4
};

typedef struct {
    int steering;
    unsigned int throttle;
    unsigned int brake;
    unsigned int buttons;
} MflInputSample;

#endif
