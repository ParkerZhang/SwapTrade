#pragma once

#include <mutex>
#include <string>
#include <functional>
#include <quickfix/SessionID.h>

class OrderStore;

struct MatchResult {
    std::string orderId;
    std::string execId;
    std::string status;
    double cumQty = 0;
    double avgPx = 0;
    double lastShares = 0;
    double lastPx = 0;
};

class Matcher {
public:
    enum Mode { AUTO, MANUAL };

    explicit Matcher(OrderStore& store);

    Mode getMode() const;
    void setMode(Mode mode);
    std::string modeStr() const;

    MatchResult processNewOrder(const std::string& clOrdId, double orderQty, double price,
                                const FIX::SessionID& sessionID);

    bool matchOrder(const std::string& clOrdId, double price, double qty);
    bool rejectOrder(const std::string& clOrdId, const std::string& reason);
    bool cancelOrder(const std::string& clOrdId);

    std::string genOrderID();
    std::string genExecID();

private:
    OrderStore& store_;
    Mode mode_ = AUTO;
    mutable std::mutex mutex_;
    int nextOrderId_ = 0;
    int nextExecId_ = 0;
};
