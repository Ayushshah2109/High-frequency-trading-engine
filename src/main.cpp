#include <bits/stdc++.h>
#include "MatchingEngine.hpp" 

using namespace std;

int main() {
    MatchingEngine engine;
    
    cout << "--- Starting HFT Engine ---" << endl;
    
    Order sellOrder(1, "AAPL", Side::SELL, OrderKind::LIMIT, TimeInForce::GTC, 100.00, 10, 1);
    engine.submitOrder(sellOrder);
    cout << "Added Sell Order: 10 @ $100.00" << endl;

    
    Order buyOrder(2, "AAPL", Side::BUY, OrderKind::LIMIT, TimeInForce::GTC, 100.00, 5, 2);
    engine.submitOrder(buyOrder);
    cout << "Added Buy Order: 5 @ $100.00" << endl;

    
    this_thread::sleep_for(chrono::milliseconds(10));

    Order lowBuyOrder(3, "AAPL", Side::BUY, OrderKind::LIMIT, TimeInForce::GTC, 99.00, 10, 3);
    engine.submitOrder(lowBuyOrder);
    cout << "Added Buy Order: 10 @ $99.00" << endl;
    
   
    double bid = 0.0, ask = 0.0;
    if (engine.snapshotSpread("AAPL", bid, ask)) {
        cout << "\nCurrent AAPL Spread - Bid: " << bid << " | Ask: " << ask << endl;
    } else {
        cout << "\nOrder book is empty or spread not available." << endl;
    }

  
    engine.shutdown();
    
    cout << "\n--- Engine Stats ---" << endl;
    engine.printStats();

    return 0;
}