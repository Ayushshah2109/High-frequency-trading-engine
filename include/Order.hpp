#pragma once
#include <cstdint>
#include <string>

enum class Side { BUY, SELL };
enum class OrderKind { LIMIT, MARKET };


enum class TimeInForce { GTC, IOC };

struct Order {
    uint64_t id;
    std::string symbol;
    Side side;
    OrderKind kind;
    TimeInForce tif;
    double price;        
    int quantity;         
    int remainingQty;     
    
    uint64_t sequence;

    Order(uint64_t id_, std::string sym, Side s, OrderKind k, TimeInForce t,
          double p, int qty, uint64_t seq)
        : id(id_), symbol(std::move(sym)), side(s), kind(k), tif(t),
          price(p), quantity(qty), remainingQty(qty), sequence(seq) {}
};

struct Trade {
    uint64_t tradeId;
    std::string symbol;
    uint64_t buyOrderId;
    uint64_t sellOrderId;
    double price;
    int quantity;
    uint64_t timestampNs;
};
