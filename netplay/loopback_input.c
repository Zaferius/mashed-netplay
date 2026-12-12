#include "loopback_input.h"

#include <string.h>
#include <windows.h>

enum {
    PACKET_BYTES = 24,
    PROTOCOL_VERSION = 1,
    MAX_PACKETS_PER_POLL = 64,
    BUTTON_MASK = MFL_INPUT_FIRE | MFL_INPUT_DROP | MFL_INPUT_TAUNT
};

static uint32_t read_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
}

static int is_live(const MflLoopbackInput *input, uint32_t now)
{
    return input->peer_port != 0 && now - input->received_at < MFL_INPUT_STALE_MS;
}

static void accept_packet(MflLoopbackInput *input, const unsigned char *packet,
                          int size, uint16_t source_port, uint32_t now)
{
    uint32_t session;
    uint32_t sequence;
    uint32_t sent_at;
    unsigned int encoded_steering;
    int steering;

    if (size != PACKET_BYTES || memcmp(packet, "MFLI", 4) != 0 ||
        packet[4] != PROTOCOL_VERSION || (packet[5] & ~BUTTON_MASK) != 0 ||
        packet[6] != 0 || packet[7] != 0)
        return;

    session = read_u32(packet + 8);
    sequence = read_u32(packet + 12);
    sent_at = read_u32(packet + 16);
    encoded_steering = ((unsigned int)packet[20] << 8) | packet[21];
    steering = (int)encoded_steering;
    if (encoded_steering >= 0x8000)
        steering -= 0x10000;
    if (session == 0 || steering < -255 || steering > 255 ||
        now - sent_at >= MFL_INPUT_STALE_MS)
        return;

    if (source_port == input->peer_port && session == input->session) {
        uint32_t delta = sequence - input->sequence;
        if (delta == 0 || delta >= UINT32_C(0x80000000))
            return;
    } else if (is_live(input, now)) {
        return;
    }

    input->sample.steering = steering;
    input->sample.throttle = packet[22];
    input->sample.brake = packet[23];
    input->sample.buttons = packet[5];
    input->session = session;
    input->sequence = sequence;
    input->peer_port = source_port;
    input->received_at = sent_at;
}

int mfl_loopback_input_open(MflLoopbackInput *input, uint16_t port)
{
    WSADATA winsock;
    struct sockaddr_in address = {0};
    int address_size = sizeof(address);
    int exclusive = 1;
    u_long nonblocking = 1;

    memset(input, 0, sizeof(*input));
    input->socket_handle = INVALID_SOCKET;
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0)
        return 0;

    input->socket_handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (input->socket_handle == INVALID_SOCKET) {
        WSACleanup();
        return 0;
    }

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    if (setsockopt(input->socket_handle, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                   (const char *)&exclusive, sizeof(exclusive)) == SOCKET_ERROR ||
        ioctlsocket(input->socket_handle, FIONBIO, &nonblocking) == SOCKET_ERROR ||
        bind(input->socket_handle, (const struct sockaddr *)&address, address_size) == SOCKET_ERROR ||
        getsockname(input->socket_handle, (struct sockaddr *)&address, &address_size) == SOCKET_ERROR) {
        mfl_loopback_input_close(input);
        return 0;
    }

    input->local_port = ntohs(address.sin_port);
    return 1;
}

void mfl_loopback_input_close(MflLoopbackInput *input)
{
    if (input->socket_handle != INVALID_SOCKET) {
        closesocket(input->socket_handle);
        WSACleanup();
        input->socket_handle = INVALID_SOCKET;
    }
    input->peer_port = 0;
    input->local_port = 0;
}

int mfl_loopback_input_poll(MflLoopbackInput *input, MflInputSample *sample)
{
    unsigned int received;

    memset(sample, 0, sizeof(*sample));
    if (input->socket_handle == INVALID_SOCKET)
        return 0;

    for (received = 0; received < MAX_PACKETS_PER_POLL; ++received) {
        struct sockaddr_in source = {0};
        int address_size = sizeof(source);
        unsigned char packet[PACKET_BYTES + 1];
        int size = recvfrom(input->socket_handle, (char *)packet, sizeof(packet),
                            0, (struct sockaddr *)&source, &address_size);
        if (size == SOCKET_ERROR) {
            if (WSAGetLastError() == WSAEMSGSIZE)
                continue;
            break;
        }

        if (source.sin_family == AF_INET && source.sin_addr.s_addr == htonl(INADDR_LOOPBACK))
            accept_packet(input, packet, size, ntohs(source.sin_port), GetTickCount());
    }

    if (!is_live(input, GetTickCount()))
        return 0;
    *sample = input->sample;
    return 1;
}
