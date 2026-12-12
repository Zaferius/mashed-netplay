/* Exercise the actual x86 DLL with a separate loopback sender. */
#include "../../netplay/race_link.h"
#include <winsock2.h>
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static SOCKET bind_local(struct sockaddr_in *address)
{
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int size = sizeof *address;
    assert(s != INVALID_SOCKET);
    address->sin_family = AF_INET;
    address->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address->sin_port = 0;
    assert(!bind(s, (const struct sockaddr *)address, size));
    assert(!getsockname(s, (struct sockaddr *)address, &size));
    return s;
}

static void send_setup(SOCKET peer, unsigned char *packet, int size, DWORD age)
{
    unsigned long timestamp = htonl(GetTickCount() - age);
    memcpy(packet + 12, &timestamp, sizeof timestamp);
    assert(send(peer, (const char *)packet, size, 0) == size);
}

static void check_bodies(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    /* Last accepted setup sequence was 2. Invalid frames must neither advance
       the sequence nor partially overwrite the consumer's previous frame. */
    unsigned char packet[540] = {'M','F','S','I', 0,0,0,1, 0,0,0,3};
    MflNetplayFrame frame = {0}, original;
    unsigned int slot, i;
    const unsigned int offset[] = {0, 4, 8, 12, 16, 20, 16, 20, 16};
    const unsigned long invalid[] = {1, 3, 5, 2, 0x424c0000, 0xbf800000, 0x7fc00000, 0x7f800000, 0x42480002};
    packet[27] = 6;
    packet[35] = 1;
    frame.tick = 1234;
    original = frame;
    send_setup(peer, packet, 248, 0);
    /* Motion starts at 436, the camera basis at 476 and the lens at 524. */
    packet[436] = 0x7f;
    packet[437] = 0x80; /* infinite angular velocity */
    send_setup(peer, packet, sizeof packet, 0);
    packet[436] = packet[437] = 0;
    packet[468] = 0xbf; /* negative angular speed */
    send_setup(peer, packet, sizeof packet, 0);
    packet[468] = 0;
    packet[524] = 0x3f; /* missing basis */
    send_setup(peer, packet, sizeof packet, 0);
    packet[476] = packet[492] = packet[508] = 0x3f;
    packet[477] = packet[493] = packet[509] = 0x80;
    packet[480] = 0x3f; /* skewed basis */
    send_setup(peer, packet, sizeof packet, 0);
    packet[480] = 0;
    packet[524] = 0x41; packet[525] = 0x10; /* lens above 8 */
    send_setup(peer, packet, sizeof packet, 0);
    packet[524] = 0x3f; packet[525] = 0;
    packet[456] = 0xbf; packet[457] = 0x80;
    packet[468] = 0x3f; packet[469] = 0x80;
    packet[475] = 7;
    for (slot = 0; slot < 2; ++slot) {
        unsigned char *body = packet + 248 + slot * 40;
        for (i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
            unsigned long bad = htonl(invalid[i]);
            memcpy(body + offset[i], &bad, 4);
            send_setup(peer, packet, sizeof packet, 0);
            memset(body + offset[i], 0, 4);
        }
    }
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 0);
    assert(!memcmp(&frame, &original, sizeof frame));
    packet[250] = 0x30;
    packet[251] = 0x38;
    packet[255] = 2;
    packet[259] = 3;
    packet[263] = 1;
    packet[264] = 0x42;
    packet[265] = 0x48;
    packet[268] = 0x42;
    packet[269] = 0x48;
    packet[271] = 1;
    packet[324] = 0x80;
    send_setup(peer, packet, sizeof packet, 0);
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 1);
    assert(frame.bodies[0].flags == 0x3038 && frame.bodies[0].variant == 2);
    assert(frame.bodies[0].controls_disabled == 1 && frame.bodies[0].status == 3);
    assert(frame.bodies[0].damage[0] == 50.0f && frame.bodies[1].visible_parts[3] == 0x80000000u);
    assert(frame.bodies[0].damage[1] == 50.000003814697265625f);
    assert(frame.motion[1].angular_velocity[0] == -1 && frame.motion[1].angular_speed == 1);
    assert(frame.motion[1].spawn == 7 && frame.camera_fov == 0.5f && frame.camera_pose[8] == 1);
}

static void check_pickups(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char packet[1141] = {'M','F','S','I', 0,0,0,1, 0,0,0,4};
    unsigned char *last = packet + 540 + 24 * 24;
    const unsigned char invalid[] = {4, 23, 2, 1};
    unsigned int i;
    MflNetplayFrame frame = {0}, original;
    packet[27] = 6;
    packet[35] = 1;
    packet[539] = 26;
    frame.tick = 4321;
    original = frame;
    send_setup(peer, packet, 1140, 0);
    packet[539] = 25;
    send_setup(peer, packet, 1139, 0);
    send_setup(peer, packet, 1141, 0);
    for (i = 0; i < 4; ++i) {
        last[i] = invalid[i];
        send_setup(peer, packet, 1140, 0);
        last[i] = 0;
    }
    for (i = 4; i < 24; i += 4) {
        last[i] = 0x7f;
        last[i + 1] = 0x80;
        send_setup(peer, packet, 1140, 0);
        last[i] = last[i + 1] = 0;
    }
    last[4] = 0xc0; /* timer -2 */
    send_setup(peer, packet, 1140, 0);
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 0);
    assert(!memcmp(&frame, &original, sizeof frame));
    last[0] = 2;
    last[1] = 19;
    last[4] = 0x40;
    last[5] = 0xa0;
    send_setup(peer, packet, 1140, 0);
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 1);
    assert(frame.pickup_count == 25 && frame.pickups[24].state == 2);
    assert(frame.pickups[24].icon == 19 && frame.pickups[24].remaining == 5.0f);
}

static void check_paths(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char packet[540] = {'M','F','S','I', 0,0,0,1, 0,0,0,5};
    const unsigned long bad[] = {0x7fc00000, 0x7f800000, 0xbf800000, 0x48000000};
    MflNetplayFrame frame = {0}, original;
    unsigned int i;
    unsigned char *last = packet + 328 + 7 * 8;
    packet[27] = 6;
    packet[35] = 1;
    frame.tick = 6789;
    original = frame;
    last[4] = 0x40; /* inactive path with a nonzero cursor */
    send_setup(peer, packet, sizeof packet, 0);
    last[2] = 0x1c;
    last[3] = 0x21; /* 7201 */
    send_setup(peer, packet, sizeof packet, 0);
    last[3] = 0x20;
    for (i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        unsigned long bits = htonl(bad[i]);
        memcpy(last + 4, &bits, 4);
        send_setup(peer, packet, sizeof packet, 0);
    }
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 0);
    assert(!memcmp(&frame, &original, sizeof frame));
    last[4] = 0x40;
    packet[331] = 1;
    send_setup(peer, packet, sizeof packet, 0);
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 1);
    assert(frame.paths[0].turn == 1 && !frame.paths[1].turn);
    assert(frame.paths[7].turn == 7200 && frame.paths[7].time == 2.0f);
}

static void check_hazards(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char packet[1337] = {'M','F','S','I', 0,0,0,1, 0,0,0,6};
    unsigned char *rotating = packet + 1140;
    MflNetplayFrame frame = {0}, original;
    unsigned int i;
    const unsigned long bad_cursor[] = {0x7fc00000, 0x7f800000, 0xbf800000, 0x3f800001};
    packet[27] = 6;
    packet[31] = 2;
    packet[35] = 1;
    packet[539] = 25;
    frame.tick = 2345;
    original = frame;
    send_setup(peer, packet, 1140, 0); /* no rotating model section */
    send_setup(peer, packet, 1337, 0);
    for (i = 0; i < sizeof bad_cursor / sizeof bad_cursor[0]; ++i) {
        unsigned long bits = htonl(bad_cursor[i]);
        memcpy(packet + 400, &bits, 4);
        send_setup(peer, packet, 1336, 0);
    }
    memset(packet + 400, 0, 4);
    rotating[0] = 0x7f;
    rotating[1] = 0x80;
    send_setup(peer, packet, 1336, 0);
    rotating[0] = 0x40;
    rotating[1] = 0x40; /* invalid basis magnitude 3 */
    send_setup(peer, packet, 1336, 0);
    rotating[0] = 0;
    rotating[1] = 0;
    rotating[192] = 0xbf;
    rotating[193] = 0x80;
    send_setup(peer, packet, 1336, 0);
    rotating[192] = 0x40;
    rotating[193] = 0x80;
    packet[31] = 30;
    send_setup(peer, packet, 1336, 0); /* unexpected rotating model section */
    packet[392] = 0x3f;
    packet[393] = 0x80;
    send_setup(peer, packet, 1140, 0); /* cursor on an unrelated course */
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 0);
    assert(!memcmp(&frame, &original, sizeof frame));
    packet[31] = 2;
    rotating[0] = 0x3f;
    rotating[1] = 0x80;
    send_setup(peer, packet, 1336, 0);
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 1);
    assert(frame.course == 2 && frame.pickup_count == 25);
    assert(frame.hazard_cursor[0] == 1.0f && frame.rotating[0][0] == 1.0f && frame.shadow_length == 4.0f);
}

static void check_inventory(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char packet[1441] = {'M','F','S','I', 0,0,0,1, 0,0,0,7};
    unsigned char *equipment = packet + 404;
    unsigned char *last_model = packet + 1388;
    MflNetplayFrame frame = {0}, original;
    packet[27] = 6;
    packet[31] = 2;
    packet[35] = 1;
    packet[539] = 25;
    frame.tick = 3456;
    original = frame;
    equipment[2] = equipment[10] = 1;
    equipment[3] = 19;
    equipment[11] = 7;
    equipment[4] = 0x3f;
    equipment[5] = 0x80;
    packet[1339] = last_model[3] = 1;
    send_setup(peer, packet, 1439, 0);
    send_setup(peer, packet, 1441, 0);
    equipment[11] = 13;
    send_setup(peer, packet, 1440, 0);
    equipment[11] = 7;
    equipment[2] = 2;
    send_setup(peer, packet, 1440, 0);
    equipment[2] = 1;
    equipment[3] = 0;
    send_setup(peer, packet, 1440, 0);
    equipment[3] = 19;
    equipment[4] = 0x7f;
    equipment[5] = 0xc0;
    send_setup(peer, packet, 1440, 0);
    equipment[4] = 0x3f;
    equipment[5] = 0x81;
    send_setup(peer, packet, 1440, 0);
    equipment[5] = 0x80;
    last_model[4] = 0x7f;
    last_model[5] = 0x80;
    send_setup(peer, packet, 1440, 0);
    last_model[4] = 0x3f;
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 0);
    assert(!memcmp(&frame, &original, sizeof frame));
    send_setup(peer, packet, 1440, 0);
    Sleep(10);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL) == 1);
    assert(frame.inventory[0].id == 19 && frame.inventory[0].charge == 1.0f && frame.inventory[0].has_model);
    assert(frame.inventory[1].id == 7 && frame.inventory[1].charge == 0.0f);
    assert(frame.inventory[1].visible_atomics == 1 && frame.inventory[1].pose[0] == 1.0f);
}

static void check_oil(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char main_frame[540] = {'M','F','S','I', 0,0,0,1, 0,0,0,8};
    unsigned char bank[929] = {'M','F','O','I', 0,0,0,1, 0,0,0,8};
    MflNetplayFrame frame = {0}, before;
    unsigned int i;
#define NEXT_FRAME() exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL)
    main_frame[19] = bank[23] = 20;
    main_frame[27] = 6;
    main_frame[31] = bank[27] = 30;
    main_frame[35] = bank[19] = 1;
    main_frame[423] = 3; /* main mask contains slots zero and one */
    main_frame[424] = 0xff;
    main_frame[425] = 0xff; /* all slots in the last bank */
    bank[31] = 1;
    bank[32] = 0x3f;
    bank[36] = 0x3f;
    bank[37] = 0x80;
    send_setup(peer, bank, 87, 0);
    send_setup(peer, bank, 89, 0);
    send_setup(peer, bank, 88, 500);
    bank[7] = 2;
    send_setup(peer, bank, 88, 0);
    bank[7] = 1;
    bank[29] = 4;
    send_setup(peer, bank, 88, 0);
    bank[29] = 0;
    bank[32] = 0x7f;
    bank[33] = 0xc0;
    send_setup(peer, bank, 88, 0);
    bank[32] = 0x3f;
    bank[33] = 0;
    bank[36] = 0x40;
    bank[37] = 0x40;
    send_setup(peer, bank, 88, 0);
    bank[36] = 0x3f;
    bank[37] = 0x80;
    bank[76] = 0x7f; /* first position component */
    bank[77] = 0x80;
    send_setup(peer, bank, 88, 0);
    bank[76] = bank[77] = 0;
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.oil_active[0] == 3 && frame.oil_active[1] == 0xffff0000u);
    assert(!frame.oil_visible[0] && !frame.oil_visible[1]);

    /* Both pages use the same sequence. Neither can be delivered as a race frame. */
    main_frame[11] = bank[11] = 9;
    send_setup(peer, bank, 88, 0);
    bank[29] = 3;
    bank[30] = bank[31] = 255;
    for (i = 1; i < 16; ++i)
        memcpy(bank + 32 + i * 56, bank + 32, 56);
    send_setup(peer, bank, 928, 0);
    before = frame;
    Sleep(10);
    assert(NEXT_FRAME() == 0 && !memcmp(&frame, &before, sizeof frame));
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1);
    assert(frame.oil_visible[0] == 1 && frame.oil_visible[1] == 0xffff0000u);
    assert(frame.oil[0].life == 0.5f && frame.oil[63].scale == 1.0f && frame.oil_bank_tick[3] == 20);

    /* Loss holds the last applicable page. The main frame still removes slots. */
    main_frame[11] = 10;
    main_frame[19] = 21;
    main_frame[424] = main_frame[425] = 0;
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.oil_visible[0] == 1 && !frame.oil_visible[1]);
    assert(frame.oil_bank_tick[0] == 20 && frame.tick == 21);
    main_frame[11] = 11;
    main_frame[423] = 0;
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.oil_visible[0]);
    main_frame[11] = 12;
    main_frame[423] = 1;
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.oil_visible[0]); /* slot reused before its page */
    main_frame[11] = bank[11] = 13;
    main_frame[35] = 2; /* stale page from round one */
    bank[29] = bank[30] = 0;
    bank[31] = 1;
    send_setup(peer, bank, 88, 0);
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.oil_visible[0]);
#undef NEXT_FRAME
}

static void check_mortar(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char main_frame[540] = {'M','F','S','I', 0,0,0,1, 0,0,0,14};
    unsigned char bank[1121] = {'M','F','M','I', 0,0,0,1, 0,0,0,14};
    unsigned char oil[88] = {'M','F','O','I', 0,0,0,1, 0,0,0,15};
    MflNetplayFrame frame = {0}, before;
    unsigned int i;
#define NEXT_FRAME() exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL)
    main_frame[19] = bank[23] = oil[23] = 23;
    main_frame[27] = 6;
    main_frame[31] = bank[27] = oil[27] = 30;
    main_frame[35] = bank[19] = oil[19] = 2;
    main_frame[428] = main_frame[429] = 255; /* second bank */
    main_frame[431] = 3;
    bank[31] = 1;
    bank[35] = 21; /* launch tick */
    bank[36] = 0x3f; /* age 0.5 */
    bank[40] = 0x40; /* basis component 2.0 */
    bank[88] = 0xc0; /* launch x -2.0 */
    send_setup(peer, bank, 99, 0);
    send_setup(peer, bank, 101, 0);
    send_setup(peer, bank, 100, 500);
    bank[29] = 2;
    send_setup(peer, bank, 100, 0);
    bank[29] = 0;
    bank[35] = 24;
    send_setup(peer, bank, 100, 0);
    bank[35] = 0;
    send_setup(peer, bank, 100, 0);
    bank[35] = 21;
    bank[36] = 0x7f;
    bank[37] = 0xc0;
    send_setup(peer, bank, 100, 0);
    bank[36] = 0x3f;
    bank[37] = 0;
    bank[41] = 0x40;
    send_setup(peer, bank, 100, 0);
    bank[41] = 0;
    bank[88] = 0x7f;
    bank[89] = 0x80;
    send_setup(peer, bank, 100, 0);
    bank[88] = 0xc0;
    bank[89] = 0;
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.mortar_active == 0xffff0003u && !frame.mortar_visible);

    main_frame[11] = bank[11] = 15;
    main_frame[423] = oil[31] = 1;
    oil[36] = 0x3f;
    oil[37] = 0x80;
    send_setup(peer, bank, 100, 0);
    bank[29] = 1;
    bank[30] = bank[31] = 255;
    for (i = 1; i < 16; ++i)
        memcpy(bank + 32 + i * 68, bank + 32, 68);
    send_setup(peer, bank, 1120, 0);
    send_setup(peer, oil, sizeof oil, 0);
    before = frame;
    Sleep(10);
    assert(NEXT_FRAME() == 0 && !memcmp(&frame, &before, sizeof frame));
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.mortar_visible == 0xffff0001u && frame.oil_visible[0] == 1);
    assert(frame.mortar[0].launch_tick == 21 && frame.mortar[31].age == 0.5f);
    assert(frame.mortar[0].pose[0] == 2.0f && frame.mortar[31].launch_position[0] == -2.0f);

    main_frame[11] = 16;
    main_frame[19] = 24;
    main_frame[428] = main_frame[429] = 0;
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.mortar_visible == 1 && frame.mortar_bank_tick[0] == 23);
    main_frame[11] = 17;
    main_frame[431] = 0;
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.mortar_visible && frame.oil_visible[0] == 1);
    main_frame[11] = 18;
    main_frame[431] = 1;
    send_setup(peer, main_frame, sizeof main_frame, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.mortar_visible);
#undef NEXT_FRAME
}

static void check_impacts(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char primary[540] = {'M','F','S','I', 0,0,0,1, 0,0,0,19};
    unsigned char page[1313] = {'M','F','X','I', 0,0,0,1, 0,0,0,19};
    MflNetplayFrame frame = {0}, before;
    unsigned int i;
#define NEXT_FRAME() exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL)
    primary[19] = page[23] = 40;
    primary[27] = 6;
    primary[31] = page[27] = 30;
    primary[35] = page[19] = 2;
    page[31] = page[35] = 1;
    page[39] = 40; /* event tick */
    page[40] = 0x3f; /* X = 0.5 */
    page[52] = 0x40; /* smoke scale = 2 */
    page[56] = 0x3f; /* mark scale = 0.5 */
    page[60] = 0x3f; /* first basis component = 0.5 */
    send_setup(peer, page, 111, 0);
    send_setup(peer, page, 113, 0);
    send_setup(peer, page, 112, 500);
    page[7] = 2;
    send_setup(peer, page, 112, 0);
    page[7] = 1;
    page[31] = 17;
    send_setup(peer, page, 112, 0);
    page[31] = 1;
    page[39] = 41; /* future event */
    send_setup(peer, page, 112, 0);
    page[39] = 22; /* outside replay window */
    send_setup(peer, page, 112, 0);
    page[39] = 40;
    page[56] = 0; /* absent marker with a nonempty pose */
    send_setup(peer, page, 112, 0);
    page[56] = 0x3f;
    page[52] = 0x7f;
    page[53] = 0xc0;
    send_setup(peer, page, 112, 0);
    page[52] = 0x40;
    page[53] = 0;
    page[111] = 4; /* unknown effect kind */
    send_setup(peer, page, 112, 0);
    page[111] = MFL_FX_ROCKET; /* incorrect paired scales */
    send_setup(peer, page, 112, 0);
    page[111] = MFL_FX_EXHAUST; /* invalid shade and nonzero unused fields */
    send_setup(peer, page, 112, 0);
    page[111] = MFL_FX_BLAST;
    send_setup(peer, page, 112, 0);
    page[111] = MFL_FX_MORTAR;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.impact_count);
    before = frame;

    /* A full page can arrive before its primary frame. Duplicate serials
       invalidate the entire page without changing the accepted race. */
    primary[11] = page[11] = 20;
    page[31] = 16;
    for (i = 1; i < 16; ++i) {
        memcpy(page + 32 + 80 * i, page + 32, 80);
        page[35 + 80 * i] = (unsigned char)(i + 1);
    }
    page[35 + 80 * 15] = 15;
    send_setup(peer, page, 1312, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 0 && !memcmp(&frame, &before, sizeof frame));
    page[35 + 80 * 15] = 16;
    page[111 + 80 * 12] = MFL_FX_ROCKET;
    page[52 + 80 * 12] = 0x3f; page[53 + 80 * 12] = 0x80;
    page[56 + 80 * 12] = 0x40;
    memset(page + 52 + 80 * 13, 0, 56);
    page[111 + 80 * 13] = MFL_FX_EXHAUST;
    page[52 + 80 * 13] = 0x43; /* grey 128 */
    memset(page + 52 + 80 * 14, 0, 56);
    page[111 + 80 * 14] = MFL_FX_BLAST;
    memset(page + 56 + 80 * 15, 0, 52); /* final blast has no floor marker */
    send_setup(peer, page, 1313, 0);
    send_setup(peer, page, 1312, 0);
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.impact_count == 16);
    assert(frame.impacts[12].kind == MFL_FX_ROCKET && frame.impacts[12].large_scale == 2);
    assert(frame.impacts[13].kind == MFL_FX_EXHAUST && frame.impacts[13].grey == 128);
    assert(frame.impacts[14].kind == MFL_FX_BLAST);
    assert(frame.impacts[15].serial == 16 && frame.impacts[15].tick == 40);
    assert(!frame.impacts[15].mark_scale && !frame.impacts[15].surface_pose[0]);
    assert(frame.impacts[0].position[0] == 0.5f && frame.impacts[0].smoke_scale == 2.0f);
    assert(frame.impacts[0].mark_scale == 0.5f && frame.impacts[0].surface_pose[0] == 0.5f);
    primary[11] = 21;
    primary[19] = 43;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.impact_count == 16); /* lost repeated page */
    primary[11] = 22;
    primary[35] = 3;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.impact_count);
    primary[11] = 23;
    primary[35] = 2;
    primary[19] = 58;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.impact_count); /* aged out */
#undef NEXT_FRAME
}

static void check_rockets(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char primary[540] = {'M','F','S','I', 0,0,0,1, 0,0,0,24};
    unsigned char page[393] = {'M','F','R','I', 0,0,0,1, 0,0,0,24};
    MflNetplayFrame frame = {0}, before;
    unsigned int i;
#define NEXT_FRAME() exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL)
    primary[19] = page[23] = 60;
    primary[27] = 6;
    primary[31] = page[27] = 30;
    primary[35] = page[19] = 2;
    primary[435] = 32;
    before = frame;
    send_setup(peer, primary, sizeof primary, 0); /* out-of-range active bit */
    Sleep(10);
    assert(NEXT_FRAME() == 0 && !memcmp(&frame, &before, sizeof frame));

    primary[435] = 31;
    page[31] = 1;
    page[35] = 57; /* launch tick */
    page[36] = 0x3f; /* age 0.5 */
    page[40] = 0x3f;
    page[88] = 0xc0; /* launch X = -2 */
    page[103] = 1;
    send_setup(peer, page, 103, 0);
    send_setup(peer, page, 105, 0);
    page[103] = 2;
    send_setup(peer, page, 104, 0);
    page[103] = 1;
    page[31] = 32;
    send_setup(peer, page, 104, 0);
    page[31] = 1;
    page[29] = 1;
    send_setup(peer, page, 104, 0);
    page[29] = 0;
    page[35] = 61;
    send_setup(peer, page, 104, 0);
    page[35] = 57;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.rocket_active == 31 && !frame.rocket_visible);

    primary[11] = page[11] = 25;
    page[31] = 31;
    for (i = 1; i < 5; ++i)
        memcpy(page + 32 + i * 72, page + 32, 72);
    page[103 + 4 * 72] = 0;
    send_setup(peer, page, 392, 0);
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.rocket_visible == 31 && frame.rocket_page_tick == 60);
    assert(frame.rockets[0].owner == 1 && frame.rockets[4].owner == 0);
    assert(frame.rockets[4].flight.launch_tick == 57 && frame.rockets[0].flight.launch_position[0] == -2.0f);

    primary[11] = 26;
    primary[19] = 61;
    primary[435] = 1;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.rocket_visible == 1 && frame.rocket_page_tick == 60);
    primary[11] = 27;
    primary[435] = 17;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && frame.rocket_visible == 1); /* slot reused without a fresh page */
    primary[11] = 28;
    primary[35] = 3;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(NEXT_FRAME() == 1 && !frame.rocket_visible);
#undef NEXT_FRAME
}

static void check_props(SOCKET peer, MflRaceLink exchange, unsigned short local, unsigned short remote)
{
    unsigned char primary[540] = {'M','F','S','I', 0,0,0,1, 0,0,0,40};
    unsigned char page[929] = {'M','F','D','I', 0,0,0,1, 0,0,0,40};
    MflNetplayFrame frame = {0};
    unsigned int i;
#define READ_PROP() exchange(MFL_NETPLAY_CLIENT, local, remote, 0, &frame, NULL, NULL)
    primary[19] = page[23] = 60;
    primary[27] = 6;
    primary[31] = page[27] = 3;
    primary[35] = page[19] = 4;
    primary[534] = 1; /* slot eight exceeds the drum pool */
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(READ_PROP() == 0);
    primary[534] = 0;
    primary[535] = 0x80;
    primary[528] = primary[529] = 0xff;
    page[29] = 2;
    page[30] = 1;
    page[35] = 2;
    send_setup(peer, page, 88, 0);
    page[30] = 0; page[31] = 0x80;
    page[35] = 3; /* invalid drum state */
    send_setup(peer, page, 88, 0);
    page[35] = 2;
    page[36] = 0x7f; page[37] = 0x80;
    send_setup(peer, page, 88, 0);
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(READ_PROP() == 1 && !frame.prop_visible[1]);
    page[36] = 0x3f; page[37] = 0;
    page[11] = primary[11] = 41;
    send_setup(peer, page, 88, 0);
    page[29] = 1; page[30] = page[31] = 0xff;
    page[35] = 3;
    for (i = 1; i < 16; ++i)
        memcpy(page + 32 + 56 * i, page + 32, 56);
    send_setup(peer, page, 928, 0);
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(READ_PROP() == 1 && frame.prop_visible[0] == 0xffff0000u && frame.prop_visible[1] == 0x80);
    assert(frame.prop[31].state == 3 && frame.prop[39].state == 2 && frame.prop[39].time == 0.5f);
    primary[11] = 42; primary[19] = 61; primary[535] = 0;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(READ_PROP() == 1 && frame.prop_visible[0] && !frame.prop_visible[1]);
    primary[11] = 43; primary[35] = 5;
    send_setup(peer, primary, sizeof primary, 0);
    Sleep(10);
    assert(READ_PROP() == 1 && !frame.prop_visible[0]);
#undef READ_PROP
}

int main(int argc, char **argv)
{
    WSADATA wsa;
    HMODULE dll;
    MflRaceLink exchange;
    MflRaceSetup setup = {0}, before = {0};
    struct sockaddr_in source = {0}, dest = {0};
    SOCKET peer, reservation;
    unsigned short local, remote;
    DWORD timeout = 1000;
    unsigned char packet[29] = {'M','F','P','I', 0,0,0,1, 0,0,0,1, 0,0,0,0,
                                2,0,1,3,1,2,1,0,2,0,3,2,0};
    unsigned char bad[] = {3,1,45,40,15,3,3,2,4,4,6,6};
    unsigned char reply[29];
    unsigned int i;
    assert(argc == 2);
    dll = LoadLibraryA(argv[1]);
    assert(dll);
    exchange = (MflRaceLink)(void *)GetProcAddress(dll, MFL_RACE_LINK_ENTRY);
    assert(exchange && !WSAStartup(MAKEWORD(2, 2), &wsa));
    peer = bind_local(&source);
    reservation = bind_local(&dest);
    local = ntohs(dest.sin_port);
    remote = ntohs(source.sin_port);
    assert(!connect(peer, (struct sockaddr *)&dest, sizeof dest));
    assert(!setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout));
    closesocket(reservation);
#define RECEIVE() exchange(MFL_NETPLAY_CLIENT, local, remote, 0, NULL, NULL, &setup)
    assert(RECEIVE() == 0);
    for (i = 0; i < sizeof bad; ++i) {
        unsigned char saved = packet[16 + i];
        packet[16 + i] = bad[i];
        send_setup(peer, packet, 28, 0);
        packet[16 + i] = saved;
    }
    packet[26] = packet[27];
    send_setup(peer, packet, 28, 0);
    packet[26] = 3;
    send_setup(peer, packet, 27, 0);
    send_setup(peer, packet, 29, 0);
    send_setup(peer, packet, 28, 500);
    packet[3] = 'H';
    send_setup(peer, packet, 28, 0);
    packet[3] = 'I';
    packet[2] = 'C';
    send_setup(peer, packet, 28, 0);
    packet[2] = 'P';
    Sleep(10);
    assert(RECEIVE() == 0 && !memcmp(&setup, &before, sizeof setup));
    send_setup(peer, packet, 28, 0);
    Sleep(10);
    assert(RECEIVE() == 1 && mfl_setup_valid(&setup));
    assert(setup.index == 1 && setup.course == 3 && setup.model_group == 1);
    assert(setup.vehicles[0] == 2 && setup.vehicles[1] == 0 && setup.colours[0] == 3 && setup.colours[1] == 2);
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 1, NULL, NULL, &setup) == 1);
    assert(recv(peer, (char *)reply, sizeof reply, 0) == 28);
    assert(!memcmp(reply, "MFAI", 4) && !memcmp(packet + 16, reply + 16, 12));
    before = setup;
    packet[21] = 0;
    send_setup(peer, packet, 28, 0); /* same sequence */
    packet[7] = 2;
    packet[11] = 2;
    send_setup(peer, packet, 28, 0); /* wrong session */
    Sleep(10);
    assert(RECEIVE() == 0 && !memcmp(&setup, &before, sizeof setup));
    packet[7] = 1;
    send_setup(peer, packet, 28, 0);
    Sleep(10);
    assert(RECEIVE() == 1 && setup.powerups == 0);
    setup.index = 256;
    assert(exchange(MFL_NETPLAY_CLIENT, local, remote, 1, NULL, NULL, &setup) < 0);
    check_bodies(peer, exchange, local, remote);
    check_pickups(peer, exchange, local, remote);
    check_paths(peer, exchange, local, remote);
    check_hazards(peer, exchange, local, remote);
    check_inventory(peer, exchange, local, remote);
    check_oil(peer, exchange, local, remote);
    check_mortar(peer, exchange, local, remote);
    check_impacts(peer, exchange, local, remote);
    check_rockets(peer, exchange, local, remote);
    check_props(peer, exchange, local, remote);
    closesocket(peer);
    WSACleanup();
    puts("PASS: setup, motion, camera, bodies, pickups, paths, obstacles, equipped items, oil, mortar, rocket, effect and dropped model pages.");
    return 0;
}
