#ifndef ROUTING_STRUCTS_H
#define ROUTING_STRUCTS_H

#include <cstdint>

struct OutboundAudioRoute {
    uint8_t source_channel;
    uint16_t destination_uid;

    inline bool operator==(const OutboundAudioRoute& other) const {
        return
            source_channel == other.source_channel &&
            destination_uid == other.destination_uid;
    }
};

struct InboundAudioRoute {
    uint8_t source_channel;
    uint16_t source_uid;
    uint8_t local_channel;

    inline bool operator==(const InboundAudioRoute& other) const {
        return
            source_channel == other.source_channel &&
            source_uid == other.source_uid &&
            local_channel == other.local_channel;
    }
};

struct RouteNode {
    uint8_t channel;
    uint16_t uid;

    inline bool operator==(const RouteNode& other) const {
        return channel == other.channel && uid == other.uid;
    }
};

#endif //ROUTING_STRUCTS_H
