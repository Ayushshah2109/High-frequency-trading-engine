#include "MatchingEngine.hpp"
#include <cassert>
#include <iostream>

int main() {
    MatchingEngine engine;

    Order o1(1, "TEST", Side::BUY, OrderKind::LIMIT, TimeInForce::GTC, 100.0, 10, 1);
    bool accepted = engine.submitOrder(o1);
    assert(accepted && "order before shutdown should be accepted");

    engine.shutdown();

    Order o2(2, "TEST", Side::BUY, OrderKind::LIMIT, TimeInForce::GTC, 100.0, 10, 2);
    bool rejectedAfter = engine.submitOrder(o2);
    assert(!rejectedAfter && "order submitted AFTER shutdown must be rejected, not silently dropped");

    bool cancelRejected = engine.cancelOrder("TEST", 1);
    assert(!cancelRejected && "cancel submitted after shutdown must be rejected too");

    std::cout << "[PASS] orders submitted during/after shutdown are rejected, not silently lost\n";
    return 0;
}
