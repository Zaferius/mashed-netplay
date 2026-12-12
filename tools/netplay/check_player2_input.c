#include "../../netplay/player2_input.h"
#include "../../netplay/loopback_input.h"
#include "player2_backend.h"
#include "mfl_types.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Numeric inputs here assert the documented x86 engine ABI. */
enum { APP_STATE_RACE = 3, APP_STATE_FRONTEND = 5, APP_STATE_RACE_START = 6 };
enum { RACE_PHASE_COUNTDOWN = 5, RACE_PHASE_RACING = 6, RACE_PHASE_STANDINGS = 7 };

static void check_loopback_controls(struct PlayerInput *player1, struct PlayerInput *player2)
{
    MflLoopbackInput receiver;
    MflInputSample sample;
    struct sockaddr_in destination = {0};
    unsigned char packet[24] = {
        'M', 'F', 'L', 'I', 1, MFL_INPUT_FIRE, 0, 0,
        0, 0, 0, 1, 0, 0, 0, 1,
        0, 0, 0, 0, 0xff, 0x01, 180, 12
    };
    SOCKET peer;
    uint32_t sent;
    uint32_t deadline;
    int active = 0;

    assert(mfl_loopback_input_open(&receiver, 0));
    peer = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    assert(peer != INVALID_SOCKET);
    destination.sin_family = AF_INET;
    destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    destination.sin_port = htons(receiver.local_port);

    sent = htonl(GetTickCount());
    memcpy(packet + 16, &sent, sizeof sent);
    assert(sendto(peer, (const char *)packet, sizeof packet, 0,
                  (const struct sockaddr *)&destination, sizeof destination) == sizeof packet);

    deadline = GetTickCount() + 100;
    do {
        active = mfl_loopback_input_poll(&receiver, &sample);
        if (!active)
            Sleep(1);
    } while (!active && (int32_t)(GetTickCount() - deadline) < 0);
    assert(active);
    mfl_player2_apply(player2, &sample, 0);
    assert(player1->accelerate == 16);
    assert(player2->left == 255 && player2->accelerate == 180);
    assert(player2->brake == 12 && player2->fire == 255);

    closesocket(peer);
    Sleep(MFL_INPUT_STALE_MS + 32);
    assert(!mfl_loopback_input_poll(&receiver, &sample));
    mfl_player2_apply(player2, &sample, 0);
    assert(player1->accelerate == 16);
    assert(player2->left == 0 && player2->accelerate == 0);
    assert(player2->brake == 0 && player2->fire == 0);
    mfl_loopback_input_close(&receiver);
    puts("PASS: a real UDP packet updates Player 2 only and times out to neutral.");
}


static void check_backend(const char *path)
{
    struct PlayerSlot slots[4] = {0};
    struct PlayerInput records[4] = {0};
    struct sockaddr_in destination = {0};
    MflLoopbackInput port_probe;
    HMODULE dll = LoadLibraryA(path);
    MflPlayer2Tick tick;
    SOCKET peer;
    unsigned short port;
    unsigned char packet[24] = {
        'M', 'F', 'L', 'I', 1, MFL_INPUT_FIRE, 0, 0,
        0, 0, 0, 1, 0, 0, 0, 1,
        0, 0, 0, 0, 0, 192, 100, 5
    };
    uint32_t timestamp, deadline;
    int status;

    assert(dll);
    tick = (MflPlayer2Tick)GetProcAddress(dll, MFL_PLAYER2_ENTRY);
    assert(tick);

    assert(mfl_loopback_input_open(&port_probe, 0));
    port = port_probe.local_port;
    slots[0].controller = 2;
    slots[1].controller = 1;
    records[2].accelerate = 16;
    records[1].accelerate = 7;
    assert(tick(port, slots, 3, APP_STATE_FRONTEND, RACE_PHASE_RACING, records, 0) == 0);
    assert(records[1].accelerate == 7);
    mfl_loopback_input_close(&port_probe);

    assert(tick(port, slots, 3, APP_STATE_RACE, RACE_PHASE_RACING, records, 0) == 1);
    assert(records[1].accelerate == 0 && records[2].accelerate == 16);
    peer = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    assert(peer != INVALID_SOCKET);
    destination.sin_family = AF_INET;
    destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    destination.sin_port = htons(port);
    timestamp = htonl(GetTickCount());
    memcpy(packet + 16, &timestamp, sizeof timestamp);
    assert(sendto(peer, (const char *)packet, sizeof packet, 0,
                  (const struct sockaddr *)&destination, sizeof destination) == sizeof packet);

    deadline = GetTickCount() + 100;
    do {
        status = tick(port, slots, 3, APP_STATE_RACE, RACE_PHASE_RACING, records, 0);
        if (status != 2)
            Sleep(1);
    } while (status != 2 && (int32_t)(GetTickCount() - deadline) < 0);
    assert(status == 2);
    assert(records[2].accelerate == 16);
    assert(records[1].right == 192 && records[1].accelerate == 100 && records[1].fire == 255);

    closesocket(peer);
    Sleep(MFL_INPUT_STALE_MS + 32);
    assert(tick(port, slots, 3, APP_STATE_RACE, RACE_PHASE_RACING, records, 0) == 1);
    assert(records[1].accelerate == 0 && records[1].fire == 0 && records[2].accelerate == 16);
    assert(tick(port, slots, 3, APP_STATE_RACE, RACE_PHASE_STANDINGS, records, 0) == 0);
    FreeLibrary(dll);
    puts("PASS: the x86 DLL enables the receiver in a two-human race, applies UDP only to Player 2, times out and closes.");
}

int main(int argc, char **argv)
{
    struct PlayerSlot slots[4] = {0};
    struct PlayerInput inputs[4] = {0};
    MflInputSample turning = {-255, 127, 42, MFL_INPUT_FIRE | MFL_INPUT_DROP | MFL_INPUT_TAUNT};
    MflInputSample neutral = {0};
    int index;

    slots[0].controller = 2;
    slots[1].controller = 0;
    index = mfl_player2_controller(slots, 3, APP_STATE_RACE_START, RACE_PHASE_COUNTDOWN);
    assert(index == 0);
    assert(mfl_player2_controller(slots, 3, APP_STATE_RACE, RACE_PHASE_RACING) == index);
    assert(mfl_player2_controller(slots, 1, APP_STATE_RACE, RACE_PHASE_RACING) == -1);
    assert(mfl_player2_controller(slots, 7, APP_STATE_RACE, RACE_PHASE_RACING) == -1);
    assert(mfl_player2_controller(slots, 3, APP_STATE_FRONTEND, RACE_PHASE_RACING) == -1);
    assert(mfl_player2_controller(slots, 3, APP_STATE_RACE, RACE_PHASE_STANDINGS) == -1);
    slots[1].controller = slots[0].controller;
    assert(mfl_player2_controller(slots, 3, APP_STATE_RACE, RACE_PHASE_RACING) == -1);
    slots[1].controller = -1;
    assert(mfl_player2_controller(slots, 3, APP_STATE_RACE, RACE_PHASE_RACING) == -1);

    inputs[2].accelerate = 16;
    inputs[index].menu_back = 7;
    mfl_player2_apply(&inputs[index], &turning, 1);
    assert(inputs[2].accelerate == 16);
    assert(inputs[index].left == 0 && inputs[index].right == 255);
    assert(inputs[index].direction_flags[0] == 255 && inputs[index].direction_flags[1] == 0);
    assert(inputs[index].analog_x == -1.0f && inputs[index].analog_y == 0.0f);
    assert(inputs[index].accelerate == 127 && inputs[index].brake == 42);
    assert(inputs[index].fire == 255 && inputs[index].fire_copy == 255);
    assert(inputs[index].drop == 255 && inputs[index].insult == 255);
    assert(inputs[index].menu_back == 7 && inputs[index].menu_select == 0);

    mfl_player2_apply(&inputs[index], &turning, 0);
    assert(inputs[index].left == 255 && inputs[index].right == 0);
    mfl_player2_apply(&inputs[index], &neutral, 0);
    assert(inputs[index].left == 0 && inputs[index].right == 0);
    assert(inputs[index].direction_flags[0] == 0 && inputs[index].direction_flags[1] == 0);
    assert(inputs[index].accelerate == 0 && inputs[index].brake == 0);
    assert(inputs[index].fire == 0 && inputs[index].fire_copy == 0);
    assert(inputs[index].drop == 0 && inputs[index].insult == 0);
    assert(inputs[index].menu_back == 7 && inputs[2].accelerate == 16);
    puts("PASS: Player 2 slot selection, independent controls, mirror and neutral input.");
    check_loopback_controls(&inputs[2], &inputs[index]);
    if (argc == 2)
        check_backend(argv[1]);
    return 0;
}
