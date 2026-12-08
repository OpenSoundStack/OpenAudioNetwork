// This file is part of the Open Audio Live System project, a live audio environment
// Copyright (c) 2026 - Mathis DELGADO
//
// This project is distributed under the Creative Commons CC-BY-NC-SA licence. https://creativecommons.org/licenses/by-nc-sa/4.0

#ifndef AUDIOROUTER_H
#define AUDIOROUTER_H

#include "third_party/concurrentqueue.h"
#include "netutils/LowLatSocket.h"
#include "packet_structs.h"
#include "ControlTransaction.h"
#include "NetworkMapper.h"
#include "RoutingStructs.h"
#include "RoutingTransaction.h"

#include <functional>
#include <optional>
#include <list>
#include <algorithm>

class AudioRouter {
public:
    AudioRouter(uint16_t self_uid);
    virtual ~AudioRouter() = default;

    bool init_router(const std::string& eth_interface, const std::shared_ptr<NetworkMapper>& nmapper);

    void poll_audio_data(bool async);
    void poll_local_audio_buffer();
    void poll_control_packets(bool async = true);

    void send_audio_packet(const AudioPacket &packet, uint16_t dest_uid);
    void route_audio_packet(AudioPacket &packet);

    template<class T>
    void send_control_packet(const T& pck, uint16_t dest_uid) {
        m_control_iface->send_data(pck, dest_uid);
    }

    void set_routing_callback(const std::function<void(AudioPacket&, LowLatHeader&, bool)> &callback);
    void set_control_callback(const std::function<void(ControlPacket&, LowLatHeader&)>& callback);
    void set_control_response_callback(const std::function<void(ControlResponsePacket&, LowLatHeader&)>& callback);
    void set_pipe_create_callback(const std::function<void(ControlPipeCreatePacket&, LowLatHeader&)>& callback);
    void set_control_query_callback(const std::function<void(ControlQueryPacket&, LowLatHeader&)>& callback);

    void create_inbound_route(uint8_t source_channel, uint16_t source_uid, uint8_t local_channel);
    void create_outbound_route(uint8_t source_channel, uint16_t destination_uid);

    bool delete_inbound_route(uint8_t source_channel, uint16_t source_uid, uint8_t local_channel);
    bool delete_outbound_route(uint8_t source_channel, uint16_t destination_uid);

    std::shared_ptr<ControlTransaction> remote_create_outbound_route(uint16_t remote_dev, uint8_t source_channel, uint16_t destination_uid);
    std::shared_ptr<ControlTransaction> remote_create_inbound_route(uint16_t remote_dev, uint8_t source_channel, uint16_t source_uid, uint8_t remote_channel);

    std::shared_ptr<ControlTransaction> remote_delete_outbound_route(uint16_t remote_dev, uint8_t source_channel, uint16_t destination_uid);
    std::shared_ptr<ControlTransaction> remote_delete_inbound_route(uint16_t remote_dev, uint8_t source_channel, uint16_t source_uid, uint8_t remote_channel);

    void modify_inbound_route(const InboundAudioRoute& old_route, const InboundAudioRoute& new_route);
    void prepare_remote_modify_inbound_route(std::shared_ptr<RoutingTransaction> routing_tr, const InboundAudioRoute& old_route, const InboundAudioRoute& new_route);

    void modify_outbound_route(const OutboundAudioRoute& old_route, const OutboundAudioRoute& new_route);
    void prepare_remote_modify_outbound_route(std::shared_ptr<RoutingTransaction> routing_tr, const OutboundAudioRoute& old_route, const OutboundAudioRoute& new_route);

    bool create_global_route(const RouteNode& source, const RouteNode& destination);
    bool move_global_route(const RouteNode &to, const RouteNode &old_source, const RouteNode &new_source);

    void clear_all_routes();

    std::optional<OutboundAudioRoute> get_outbound_route(uint8_t source_channel);
    std::optional<uint8_t> get_channel_inbound_route(uint8_t source_channel, uint16_t source_uid);
    std::optional<RouteNode> get_inbound_node_from_local_channel(uint8_t local_channel);

    bool ack_transaction(uint16_t transaction_id);

    std::optional<std::shared_ptr<RoutingTransaction>> find_routing_transaction_by_id(uint16_t tr_id);
private:
    void process_control_routing_packet(const ControlRoutePacket& pck, uint16_t originator);
    uint16_t get_new_transaction_id();

    std::shared_ptr<ControlTransaction> create_control_transaction();
    std::shared_ptr<RoutingTransaction> create_routing_transaction(const RouteNode& source, const RouteNode& dest);

    template<class T>
    void send_transaction(const std::shared_ptr<ControlTransaction>& transaction, uint16_t dest_uid) {
        if (transaction->get_transaction_state() != ControlTransactionState::CTR_ACK) {
            auto* pck = transaction->get_transaction_payload<T>();
            send_control_packet(pck[0], dest_uid);
            transaction->set_transaction_sent();
        }
    }

    void step_routing_transaction_process(std::shared_ptr<RoutingTransaction> rtr);

    void control_response_process(const ControlResponsePacket& pck, const LowLatHeader& hdr);

    std::unique_ptr<LowLatSocket> m_audio_iface;
    std::unique_ptr<LowLatSocket> m_control_iface;
    uint16_t m_self_uid;

    moodycamel::ConcurrentQueue<AudioPacket> m_local_audio_fifo;

    std::shared_ptr<NetworkMapper> m_nmapper;
    std::vector<OutboundAudioRoute> m_outbound_routes;
    std::vector<InboundAudioRoute> m_inbound_routes;

    std::list<std::shared_ptr<ControlTransaction>> m_control_transactions;
    std::list<std::shared_ptr<RoutingTransaction>> m_routing_transactions;

    uint16_t m_transaction_tracker;
protected:
    std::function<void(AudioPacket&, LowLatHeader&, bool)> m_routing_callback;
    std::function<void(ControlPacket&, LowLatHeader&)> m_channel_control_callback;
    std::function<void(ControlPipeCreatePacket&, LowLatHeader&)> m_pipe_create_callback;
    std::function<void(ControlResponsePacket&, LowLatHeader&)> m_control_response_callback;
    std::function<void(ControlQueryPacket&, LowLatHeader&)> m_control_query_callback;
};



#endif //AUDIOROUTER_H
