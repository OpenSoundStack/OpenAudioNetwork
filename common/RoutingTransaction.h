// This file is part of the Open Audio Live System project, a live audio environment
// Copyright (c) 2026 - Mathis DELGADO
//
// This project is distributed under the Creative Commons CC-BY-NC-SA licence. https://creativecommons.org/licenses/by-nc-sa/4.0

#ifndef ROUTING_TRANSACTION_H
#define ROUTING_TRANSACTION_H

#include <cstdint>
#include <memory>
#include <list>
#include <optional>
#include <algorithm>
#include <mutex>

#include "ControlTransaction.h"
#include "RoutingStructs.h"

class RoutingTransaction {
public:
    RoutingTransaction(const RouteNode& source, const RouteNode& dest);
    ~RoutingTransaction() = default;

    void push_inbound_tr(const std::shared_ptr<ControlTransaction>& transaction);
    void push_outbound_tr(const std::shared_ptr<ControlTransaction>& transaction);

    bool is_transaction_complete() const;
    bool has_transaction_id(uint16_t tr_id) const;

    RouteNode get_source();
    RouteNode get_dest();

    std::optional<std::shared_ptr<ControlTransaction>> get_next_inbound_tr();
    std::optional<std::shared_ptr<ControlTransaction>> get_next_outbound_tr();

    void pop_front_inbound_tr();
    void pop_front_outbount_tr();
    void pop_if_ack();

private:
    std::optional<std::shared_ptr<ControlTransaction>> get_front_internal(std::list<std::shared_ptr<ControlTransaction>>& list);

    std::list<std::shared_ptr<ControlTransaction>> m_inbound;
    std::list<std::shared_ptr<ControlTransaction>> m_outbound;

    RouteNode m_source;
    RouteNode m_dest;

    std::mutex m_obj_sync;
};


#endif // ROUTING_TRANSACTION_H
