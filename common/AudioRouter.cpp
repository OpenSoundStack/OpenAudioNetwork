// This file is part of the Open Audio Live System project, a live audio environment
// Copyright (c) 2026 - Mathis DELGADO
//
// This project is distributed under the Creative Commons CC-BY-NC-SA licence. https://creativecommons.org/licenses/by-nc-sa/4.0

#include "AudioRouter.h"

AudioRouter::AudioRouter(uint16_t self_uid) {
    m_self_uid = self_uid;
    m_routing_callback = [](AudioPacket&, LowLatHeader&, bool) {};
    m_channel_control_callback = [](ControlPacket&, LowLatHeader&) {};
    m_pipe_create_callback = [](ControlPipeCreatePacket&, LowLatHeader&) {};

    m_transaction_tracker = 0;
}

bool AudioRouter::init_router(const std::string &eth_interface, const std::shared_ptr<NetworkMapper>& nmapper) {
    m_nmapper = nmapper;

    m_audio_iface = std::make_unique<LowLatSocket>(m_self_uid, nmapper);
    if (!m_audio_iface->init_socket(eth_interface, ETH_PROTO_OANAUDIO)) {
        return false;
    }

    m_control_iface = std::make_unique<LowLatSocket>(m_self_uid, nmapper);
    if (!m_control_iface->init_socket(eth_interface, ETH_PROTO_OANCONTROL)) {
        return false;
    }

    return true;
}

void AudioRouter::poll_local_audio_buffer() {
    AudioPacket local_packet;

    while (m_local_audio_fifo.try_dequeue(local_packet)) {
        LowLatHeader llhdr{};
        llhdr.sender_uid = m_self_uid;
        llhdr.dest_uid = m_self_uid;

        m_routing_callback(local_packet, llhdr, true);
    }
}


void AudioRouter::poll_audio_data(bool async) {
    LowLatPacket<AudioPacket> rx_packet{};
    if (m_audio_iface->receive_data<LowLatPacket<AudioPacket>>(&rx_packet, async) <= 0) {
        return;
    }

    if (rx_packet.llhdr.dest_uid == m_self_uid && rx_packet.payload.header.type == PacketType::AUDIO) {
        AudioPacket pck = rx_packet.payload;
        m_routing_callback(pck, rx_packet.llhdr, false);
    }
}

void AudioRouter::poll_control_packets(bool async) {
    char raw_packet_buffer[256] = {0};
    auto* header = reinterpret_cast<LowLatPacket<CommonHeader>*>(raw_packet_buffer);

    int recv_bytes = m_control_iface->receive_data_raw(raw_packet_buffer, 128, async);

    if (recv_bytes <= 0) {
        return;
    } else {
        if (header->llhdr.dest_uid != m_self_uid) {
            return;
        }

        // If we don't know the sender yet, keep it in memory to avoid
        // responses to incoming packet to be dropped
        if (!m_nmapper->get_mac_by_uid(header->llhdr.sender_uid).has_value()) {
            PeerInfos pinfos{};
            pinfos.peer_data.self_uid = header->llhdr.sender_uid;
            memcpy(&pinfos.peer_data.self_address, header->eth_header.h_source, 6);

            m_nmapper->add_temp_peer(header->llhdr.sender_uid, pinfos);
        }

        // Packet switching
        if (header->payload.type == PacketType::CONTROL_CREATE) {
            ControlPipeCreatePacket packet_content{};

            // Extracting packet
            packet_content.header = header->payload;
            memcpy(&packet_content.packet_data, raw_packet_buffer + sizeof(LowLatPacket<CommonHeader>), sizeof(ControlPipeCreate));

            m_pipe_create_callback(packet_content, header->llhdr);
        } else if (header->payload.type == PacketType::CONTROL) {
            ControlPacket packet_content{};

            // Extracting packet
            packet_content.header = header->payload;
            memcpy(&packet_content.packet_data, raw_packet_buffer + sizeof(LowLatPacket<CommonHeader>), sizeof(ControlData));

            m_channel_control_callback(packet_content, header->llhdr);
        } else if (header->payload.type == PacketType::CONTROL_RESPONSE) {
            ControlResponsePacket packet_content{};

            packet_content.header = header->payload;
            memcpy(&packet_content.packet_data, raw_packet_buffer + sizeof(LowLatPacket<CommonHeader>), sizeof(ControlResponse));

            control_response_process(packet_content, header->llhdr);
            m_control_response_callback(packet_content, header->llhdr);
        } else if (header->payload.type == PacketType::CONTROL_QUERY) {
            ControlQueryPacket packet_content{};

            // Extracting packet
            packet_content.header = header->payload;
            memcpy(&packet_content.packet_data, raw_packet_buffer + sizeof(LowLatPacket<CommonHeader>), sizeof(ControlQuery));

            m_control_query_callback(packet_content, header->llhdr);
        } else if (header->payload.type == PacketType::CONTROL_ROUTING) {
            ControlRoutePacket packet_content{};

            packet_content.header = header->payload;
            memcpy(&packet_content.packet_data, raw_packet_buffer + sizeof(LowLatPacket<CommonHeader>), sizeof(ControlAudioRoute));

            process_control_routing_packet(packet_content, header->llhdr.sender_uid);
        }
    }
}

void AudioRouter::send_audio_packet(const AudioPacket &packet, uint16_t dest_uid) {
    if (dest_uid != m_self_uid) {
        m_audio_iface->send_data(packet, dest_uid);
    } else {
        m_local_audio_fifo.enqueue(packet);
    }
}

void AudioRouter::set_routing_callback(const std::function<void(AudioPacket&, LowLatHeader&, bool)> &callback) {
    m_routing_callback = callback;
}

void AudioRouter::set_control_callback(const std::function<void(ControlPacket&, LowLatHeader&)>& callback) {
    m_channel_control_callback = callback;
}

void AudioRouter::set_pipe_create_callback(const std::function<void(ControlPipeCreatePacket&, LowLatHeader&)>& callback) {
    m_pipe_create_callback = callback;
}

void AudioRouter::set_control_response_callback(const std::function<void(ControlResponsePacket &, LowLatHeader &)> &callback) {
    m_control_response_callback = callback;
}

void AudioRouter::set_control_query_callback(const std::function<void(ControlQueryPacket &, LowLatHeader &)> &callback) {
    m_control_query_callback = callback;
}

void AudioRouter::create_outbound_route(uint8_t source_channel, uint16_t destination_uid) {
#ifndef __ZEPHYR__
    std::cout << "Created outbound route : Channel " << (int)source_channel << " routed to device " << (int)destination_uid << std::endl;
#endif // __ZEPHYR__

    m_outbound_routes.emplace_back(
        source_channel,
        destination_uid
    );
}

void AudioRouter::create_inbound_route(uint8_t source_channel, uint16_t source_uid, uint8_t local_channel) {
#ifndef __ZEPHYR__
    std::cout << "Created inbound route : Stream (channel " <<
        (int)source_channel << ", device " << (int)source_uid << ")" <<
        " locally routed to self channel " << (int)local_channel << std::endl;
#endif // __ZEPHYR__

    m_inbound_routes.emplace_back(
        source_channel,
        source_uid,
        local_channel
    );
}

std::optional<OutboundAudioRoute> AudioRouter::get_outbound_route(uint8_t source_channel) {
    for (auto& route : m_outbound_routes) {
        if (route.source_channel == source_channel) {
            return route;
        }
    }

    return {};
}

std::optional<uint8_t> AudioRouter::get_channel_inbound_route(uint8_t source_channel, uint16_t source_uid) {
    for (auto& route : m_inbound_routes) {
        if (route.source_uid == source_uid && route.source_channel == source_channel) {
            return route.local_channel;
        }
    }

    return {};
}

void AudioRouter::route_audio_packet(AudioPacket &packet) {
    const uint8_t source_channel = packet.packet_data.source_channel;
    auto route = get_outbound_route(source_channel);

    if (route.has_value()) {
        send_audio_packet(packet, route->destination_uid);
    }
}

bool AudioRouter::create_global_route(const RouteNode& source, const RouteNode& destination) {
    auto routing_tr = std::make_shared<RoutingTransaction>(source, destination);

    // Decide which part of the route is created remotely
    if (source.uid == m_self_uid) {
        create_outbound_route(source.channel, destination.uid);
    } else {
        // Create transaction objects for async remote route creation
        auto out_tr = remote_create_outbound_route(
            source.uid,
            source.channel,
            destination.uid
        );

        routing_tr->push_outbound_tr(out_tr);
    }

    if (destination.uid == m_self_uid) {
        create_inbound_route(source.channel, source.uid, destination.channel);
    } else {
        // Create transaction objects for async remote route creation
        auto in_tr = remote_create_inbound_route(
            destination.uid,
            source.channel,
            source.uid,
            destination.channel
        );

        routing_tr->push_inbound_tr(in_tr);
    }

    m_routing_transactions.push_back(routing_tr);
    step_routing_transaction_process(routing_tr);

    return routing_tr->is_transaction_complete();
}

void AudioRouter::clear_all_routes() {
    m_inbound_routes.clear();
    m_outbound_routes.clear();
}

std::optional<RouteNode> AudioRouter::get_inbound_node_from_local_channel(uint8_t local_channel) {
    for (auto& r : m_inbound_routes) {
        if (r.local_channel == local_channel) {
            return RouteNode{r.source_channel, r.source_uid};
        }
    }

    return {};
}

std::shared_ptr<ControlTransaction> AudioRouter::remote_create_outbound_route(uint16_t remote_dev, uint8_t source_channel, uint16_t destination_uid) {
    auto transaction = create_control_transaction();

    ControlRoutePacket crp{};
    crp.header.type = PacketType::CONTROL_ROUTING;
    crp.packet_data.cmd = ControlRouteCommand::CTRL_ROUTE_CREATE_OUTBOUND;
    crp.packet_data.source_channel = source_channel;
    crp.packet_data.dest_device_uid = destination_uid;
    crp.packet_data.transaction_id = transaction->get_transaction_id();

    transaction->set_transaction_payload(crp);
    //transaction->set_transaction_sent();
    //m_control_iface->send_data(crp, remote_dev);

    return transaction;
}

std::shared_ptr<ControlTransaction> AudioRouter::remote_delete_outbound_route(uint16_t remote_dev, uint8_t source_channel, uint16_t destination_uid) {
    auto transaction = create_control_transaction();

    ControlRoutePacket crp{};
    crp.header.type = PacketType::CONTROL_ROUTING;
    crp.packet_data.cmd = ControlRouteCommand::CTRL_ROUTE_DELETE_OUTBOUND;
    crp.packet_data.source_channel = source_channel;
    crp.packet_data.dest_device_uid = destination_uid;
    crp.packet_data.transaction_id = transaction->get_transaction_id();

    transaction->set_transaction_payload(crp);
    return transaction;
}

std::shared_ptr<ControlTransaction> AudioRouter::remote_create_inbound_route(uint16_t remote_dev, uint8_t source_channel, uint16_t source_uid, uint8_t remote_channel) {
    auto transaction = create_control_transaction();

    ControlRoutePacket crp{};
    crp.header.type = PacketType::CONTROL_ROUTING;
    crp.packet_data.cmd = ControlRouteCommand::CTRL_ROUTE_CREATE_INBOUND;
    crp.packet_data.source_channel = source_channel;
    crp.packet_data.source_device_uid = source_uid;
    crp.packet_data.dest_channel = remote_channel;
    crp.packet_data.transaction_id = transaction->get_transaction_id();

    transaction->set_transaction_payload(crp);
    //transaction->set_transaction_sent();
    //send_control_packet(crp, remote_dev);

    return transaction;
}

std::shared_ptr<ControlTransaction> AudioRouter::remote_delete_inbound_route(uint16_t remote_dev, uint8_t source_channel, uint16_t source_uid, uint8_t remote_channel) {
    auto transaction = create_control_transaction();

    ControlRoutePacket crp{};
    crp.header.type = PacketType::CONTROL_ROUTING;
    crp.packet_data.cmd = ControlRouteCommand::CTRL_ROUTE_DELETE_INBOUND;
    crp.packet_data.source_channel = source_channel;
    crp.packet_data.source_device_uid = source_uid;
    crp.packet_data.dest_channel = remote_channel;
    crp.packet_data.transaction_id = transaction->get_transaction_id();

    transaction->set_transaction_payload(crp);
    return transaction;
}

uint16_t AudioRouter::get_new_transaction_id() {
    m_transaction_tracker++;
    return m_transaction_tracker;
}

void AudioRouter::process_control_routing_packet(const ControlRoutePacket &pck, uint16_t originator) {
    auto cmd = pck.packet_data.cmd;

    ControlResponsePacket resp{};
    resp.header.type = PacketType::CONTROL_RESPONSE;
    resp.packet_data.channel = 0;
    resp.packet_data.response = ControlResponseCode::ROUTE_OK;
    resp.packet_data.pid = pck.packet_data.transaction_id;

    switch (cmd) {
        case ControlRouteCommand::CTRL_ROUTE_CLEAR_ALL:
            clear_all_routes();
            break;
        case ControlRouteCommand::CTRL_ROUTE_CREATE_OUTBOUND:
            create_outbound_route(
                pck.packet_data.source_channel,
                pck.packet_data.dest_device_uid
            );
            break;
        case ControlRouteCommand::CTRL_ROUTE_CREATE_INBOUND:
            create_inbound_route(
                pck.packet_data.source_channel,
                pck.packet_data.source_device_uid,
                pck.packet_data.dest_channel
            );
            break;
        case ControlRouteCommand::CTRL_ROUTE_DELETE_OUTBOUND:
            delete_outbound_route(
                pck.packet_data.source_channel,
                pck.packet_data.dest_device_uid
            );
            break;
        case ControlRouteCommand::CTRL_ROUTE_DELETE_INBOUND:
            delete_inbound_route(
                pck.packet_data.source_channel,
                pck.packet_data.source_device_uid,
                pck.packet_data.dest_channel
            );
            break;
        default:
            break;
    }

    // No checks for now, so no possible errors
    send_control_packet(resp, originator);
}

bool AudioRouter::ack_transaction(uint16_t transaction_id) {
    auto tr = std::find_if(
        m_control_transactions.begin(), m_control_transactions.end(),
        [transaction_id](const std::shared_ptr<ControlTransaction>& pred) {
            return pred->get_transaction_id() == transaction_id;
        }
    );

    if (tr == m_control_transactions.end()) {
        return false;
    } else {
        tr->get()->ack_transaction();
        return true;
    }
}

void AudioRouter::control_response_process(const ControlResponsePacket &pck, const LowLatHeader &hdr) {
    if (pck.packet_data.response == ControlResponseCode::ROUTE_OK) {
        ack_transaction(pck.packet_data.pid);

        auto rtr = find_routing_transaction_by_id(pck.packet_data.pid);
        if (rtr.has_value() && !rtr.value()->is_transaction_complete()) {
            rtr.value()->pop_if_ack();
            step_routing_transaction_process(rtr.value());
        } else if (rtr.value()->is_transaction_complete()) {
#ifndef __ZEPHYR__
            std::cout << "Routing transaction success !!" << std::endl;
#endif // __ZEPHYR__
        }
    }
}

std::optional<std::shared_ptr<RoutingTransaction> > AudioRouter::find_routing_transaction_by_id(uint16_t tr_id) {
    auto it = std::find_if(
        m_routing_transactions.begin(),
        m_routing_transactions.end(),
        [tr_id](const std::shared_ptr<RoutingTransaction>& pred) {
            return pred->has_transaction_id(tr_id);
        }
    );

    if (it != m_routing_transactions.end()) {
        return *it;
    }

    return {};
}

bool AudioRouter::move_global_route(const RouteNode &to, const RouteNode &old_source, const RouteNode &new_source) {
    auto routing_tr = create_routing_transaction(new_source, to);

    // TODO: Adapt singular transaction to know its recipient uid as a routing change
    // can happen accross 4 devices at most

    // Modify inbound rule
    InboundAudioRoute new_inbound_rule{};
    new_inbound_rule.local_channel = to.channel;
    new_inbound_rule.source_channel = new_source.channel;
    new_inbound_rule.source_uid = new_source.uid;

    InboundAudioRoute old_inbound_rule{};
    old_inbound_rule.local_channel = to.channel;
    old_inbound_rule.source_channel = old_source.channel;
    old_inbound_rule.source_uid = old_source.uid;

    if (to.uid == m_self_uid) {
        // We're doing things locally
        modify_inbound_route(old_inbound_rule, new_inbound_rule);
    } else {
        prepare_remote_modify_inbound_route(routing_tr, old_inbound_rule, new_inbound_rule);
    }

    // Modify outbound rule
    OutboundAudioRoute old_outbound_rule{};
    old_outbound_rule.destination_uid = to.uid;
    old_outbound_rule.source_channel = old_source.channel;

    OutboundAudioRoute new_outbound_rule{};
    new_outbound_rule.destination_uid = to.uid;
    new_outbound_rule.source_channel = new_source.channel;

    if (old_source.uid == m_self_uid && new_source.uid == m_self_uid) {
        modify_outbound_route(old_outbound_rule, new_outbound_rule);
    } else {
        prepare_remote_modify_outbound_route(routing_tr, old_outbound_rule, new_outbound_rule);
    }

    step_routing_transaction_process(routing_tr);
    return routing_tr->is_transaction_complete();
}

void AudioRouter::modify_inbound_route(const InboundAudioRoute &old_route, const InboundAudioRoute &new_route) {
    auto it = std::find(m_inbound_routes.begin(), m_inbound_routes.end(), old_route);

    if (it == m_inbound_routes.end()) {
        return;
    } else {
        *it = new_route;
    }
}

void AudioRouter::prepare_remote_modify_inbound_route(std::shared_ptr<RoutingTransaction> routing_tr, const InboundAudioRoute &old_route, const InboundAudioRoute &new_route) {
    auto tr_delete_rule_inb = remote_delete_inbound_route(
        routing_tr->get_dest().uid,
        old_route.source_channel,
        old_route.source_uid,
        old_route.local_channel
    );

    routing_tr->push_inbound_tr(tr_delete_rule_inb);

    auto tr_create_rule_inb = remote_create_inbound_route(
        routing_tr->get_dest().uid,
        new_route.source_channel,
        new_route.source_uid,
        new_route.local_channel
    );
    routing_tr->push_inbound_tr(tr_create_rule_inb);
}

void AudioRouter::modify_outbound_route(const OutboundAudioRoute &old_route, const OutboundAudioRoute &new_route) {
    auto it = std::find(m_outbound_routes.begin(), m_outbound_routes.end(), old_route);

    if (it == m_outbound_routes.end()) {
        return;
    } else {
        *it = new_route;
    }
}

void AudioRouter::prepare_remote_modify_outbound_route(std::shared_ptr<RoutingTransaction> routing_tr, const OutboundAudioRoute &old_route, const OutboundAudioRoute &new_route) {
    auto tr_delete_rule_oub = remote_delete_outbound_route(
        routing_tr->get_source().uid,
        old_route.source_channel,
        old_route.destination_uid
    );

    routing_tr->push_outbound_tr(tr_delete_rule_oub);

    auto tr_create_rule_oub = remote_create_outbound_route(
        routing_tr->get_source().uid,
        new_route.source_channel,
        new_route.destination_uid
    );

    routing_tr->push_outbound_tr(tr_create_rule_oub);
}

std::shared_ptr<ControlTransaction> AudioRouter::create_control_transaction() {
    auto tr_id = get_new_transaction_id();
    auto tr = std::make_shared<ControlTransaction>(tr_id);
    m_control_transactions.push_back(tr);

    return tr;
}

std::shared_ptr<RoutingTransaction> AudioRouter::create_routing_transaction(const RouteNode& source, const RouteNode& dest) {
    auto rtr = std::make_shared<RoutingTransaction>(source, dest);
    m_routing_transactions.push_back(rtr);

    return rtr;
}

void AudioRouter::step_routing_transaction_process(std::shared_ptr<RoutingTransaction> rtr) {
    auto i_tr = rtr->get_next_inbound_tr();
    auto o_tr = rtr->get_next_outbound_tr();

    if (i_tr.has_value()) {
        send_transaction<ControlRoutePacket>(i_tr.value(), rtr->get_dest().uid);
    }

    if (o_tr.has_value()) {
        send_transaction<ControlRoutePacket>(o_tr.value(), rtr->get_source().uid);
    }
}

bool AudioRouter::delete_inbound_route(uint8_t source_channel, uint16_t source_uid, uint8_t local_channel) {
    InboundAudioRoute old_route{};
    old_route.source_channel = source_channel;
    old_route.source_uid = source_uid;
    old_route.local_channel = local_channel;

    auto count = erase(m_inbound_routes, old_route);
    assert(count <= 1 && "We should not have duplicate routes");

#ifndef __ZEPHYR__
    if (count != 0) {
        std::cout << "Deleted inbound route : Stream (channel " <<
           (int)source_channel << ", device " << (int)source_uid << ")" <<
           " locally routed to self channel " << (int)local_channel << std::endl;
    } else {
        std::cout << "Cannot delete non-existent route ! Stream (channel " <<
           (int)source_channel << ", device " << (int)source_uid << ")" <<
           " locally routed to self channel " << (int)local_channel << std::endl;
    }
#endif // __ZEPHYR__

    return count != 0;
}

bool AudioRouter::delete_outbound_route(uint8_t source_channel, uint16_t destination_uid) {
    OutboundAudioRoute old_route{};
    old_route.source_channel = source_channel;
    old_route.destination_uid = destination_uid;

    auto count = erase(m_outbound_routes, old_route);
    assert(count <= 1 && "We should not have duplicates routes");

#ifndef __ZEPHYR__
    std::cout << "Deleted outbound route : Channel " << (int)source_channel << " routed to device " << (int)destination_uid << std::endl;
#endif // __ZEPHYR__

    return count != 0;
}
