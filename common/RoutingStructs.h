#ifndef ROUTING_STRUCTS_H
#define ROUTING_STRUCTS_H

#include <cstdint>

struct OutboundAudioRoute {
    uint8_t source_channel;
    uint16_t destination_uid;
};

struct InboundAudioRoute {
    uint8_t source_channel;
    uint16_t source_uid;
    uint8_t local_channel;
};

struct RouteNode {
    uint8_t channel;
    uint16_t uid;

    inline bool operator==(const RouteNode& other) const {
        return channel == other.channel && uid == other.uid;
    }
};

#endif //ROUTING_STRUCTS_H
