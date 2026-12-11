// This file is part of the Open Audio Live System project, a live audio environment
// Copyright (c) 2026 - Mathis DELGADO
//
// This project is distributed under the Creative Commons CC-BY-NC-SA licence. https://creativecommons.org/licenses/by-nc-sa/4.0

#include "RoutingTransaction.h"

RoutingTransaction::RoutingTransaction(const RouteNode &source, const RouteNode &dest) : m_source(source), m_dest(dest) {

}

void RoutingTransaction::push_inbound_tr(const std::shared_ptr<ControlTransaction> &transaction) {
    m_inbound.push_back(transaction);
}

void RoutingTransaction::push_outbound_tr(const std::shared_ptr<ControlTransaction> &transaction) {
    m_outbound.push_back(transaction);
}

bool RoutingTransaction::is_transaction_complete() const {
    bool complete = true;

    for (auto& i : m_inbound) {
        complete &= i->get_transaction_state() == ControlTransactionState::CTR_ACK;
    }

    for (auto& o : m_outbound) {
        complete &= o->get_transaction_state() == ControlTransactionState::CTR_ACK;
    }

    return complete;
}

bool RoutingTransaction::has_transaction_id(uint16_t tr_id) const {
    auto ib_it = std::find_if(m_inbound.begin(), m_inbound.end(), [tr_id](const std::shared_ptr<ControlTransaction>& pred) {
        return tr_id == pred->get_transaction_id();
    });

    auto ob_it = std::find_if(m_outbound.begin(), m_outbound.end(), [tr_id](const std::shared_ptr<ControlTransaction>& pred) {
        return tr_id == pred->get_transaction_id();
    });

    return (ib_it != m_inbound.end()) || (ob_it != m_outbound.end());
}

RouteNode RoutingTransaction::get_source() {
    return m_source;
}

RouteNode RoutingTransaction::get_dest() {
    return m_dest;
}

std::optional<std::shared_ptr<ControlTransaction>> RoutingTransaction::get_front_internal(std::list<std::shared_ptr<ControlTransaction>>& list) {
    for (auto& e : list) {
        if (e->can_send()) {
            return e;
        }
    }

    return {};
}

std::optional<std::shared_ptr<ControlTransaction> > RoutingTransaction::get_next_inbound_tr() {
    return get_front_internal(m_inbound);
}

std::optional<std::shared_ptr<ControlTransaction> > RoutingTransaction::get_next_outbound_tr() {
    return get_front_internal(m_outbound);
}

void RoutingTransaction::pop_front_inbound_tr() {
    //m_inbound.pop_front();
}

void RoutingTransaction::pop_front_outbount_tr() {
    //m_outbound.pop_front();
}

void RoutingTransaction::pop_if_ack() {
    auto outb = get_next_outbound_tr();
    auto inb = get_next_inbound_tr();

    if (outb.has_value() && outb.value()->get_transaction_state() == ControlTransactionState::CTR_ACK) {
        pop_front_outbount_tr();
    }

    if (inb.has_value() && inb.value()->get_transaction_state() == ControlTransactionState::CTR_ACK) {
        pop_front_inbound_tr();
    }
}
