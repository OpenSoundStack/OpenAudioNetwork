// This file is part of the Open Audio Live System project, a live audio environment
// Copyright (c) 2026 - Mathis DELGADO
//
// This project is distributed under the Creative Commons CC-BY-NC-SA licence. https://creativecommons.org/licenses/by-nc-sa/4.0

#include "RoutingTransaction.h"

RoutingTransaction::RoutingTransaction(const RouteNode &source, const RouteNode &dest) : m_source(source), m_dest(dest) {

}

void RoutingTransaction::set_inbound_tr(const std::shared_ptr<ControlTransaction> &transaction) {
    m_inbound = transaction;
}

void RoutingTransaction::set_outbound_tr(const std::shared_ptr<ControlTransaction> &transaction) {
    m_outbound = transaction;
}

bool RoutingTransaction::is_transaction_complete() const {
    bool complete = true;

    if (m_inbound.has_value()) {
        complete &= m_inbound.value()->get_transaction_state() == ControlTransactionState::CTR_ACK;
    }

    if (m_outbound.has_value()) {
        complete &= m_outbound.value()->get_transaction_state() == ControlTransactionState::CTR_ACK;
    }

    return complete;
}

bool RoutingTransaction::has_transaction_id(uint16_t tr_id) const {
    return (m_inbound.has_value() && (m_inbound.value()->get_transaction_id() == tr_id)) ||
           (m_outbound.has_value() && (m_outbound.value()->get_transaction_id() == tr_id));
}

RouteNode RoutingTransaction::get_source() {
    return m_source;
}

RouteNode RoutingTransaction::get_dest() {
    return m_dest;
}
