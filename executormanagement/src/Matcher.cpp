#include "Matcher.h"
#include "OrderStore.h"
#include <iostream>
#include <ctime>
#include <sstream>
#include <iomanip>

static std::string now() {
    auto t = std::time(nullptr);
    std::tm* tm = std::gmtime(&t);
    std::ostringstream os;
    os << std::put_time(tm, "%Y-%m-%dT%H:%M:%SZ");
    return os.str();
}

Matcher::Matcher(OrderStore& store) : store_(store) {}

Matcher::Mode Matcher::getMode() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return mode_;
}

void Matcher::setMode(Mode mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    mode_ = mode;
    std::cout << "Match mode: " << (mode == AUTO ? "AUTO" : "MANUAL") << std::endl;
}

std::string Matcher::modeStr() const {
    return getMode() == AUTO ? "AUTO" : "MANUAL";
}

std::string Matcher::genOrderID() {
    return std::to_string(++nextOrderId_);
}

std::string Matcher::genExecID() {
    return std::to_string(++nextExecId_);
}

MatchResult Matcher::processNewOrder(const std::string& clOrdId, double orderQty, double price,
                                     const FIX::SessionID& sessionID) {
    std::lock_guard<std::mutex> lock(mutex_);

    Order o;
    store_.get(clOrdId, o);
    o.clOrdId = clOrdId;
    o.orderQty = orderQty;
    o.price = price;
    o.createdAt = now();
    o.senderCompId = sessionID.getTargetCompID().getString();
    o.orderId = genOrderID();

    MatchResult result;
    result.orderId = o.orderId;

    if (mode_ == AUTO) {
        result.execId = genExecID();
        result.status = "FILLED";
        result.cumQty = orderQty;
        result.avgPx = price;
        result.lastShares = orderQty;
        result.lastPx = price;

        o.status = "FILLED";
        o.cumQty = orderQty;
        o.avgPx = price;
        o.lastShares = orderQty;
        o.lastPx = price;
        o.execId = result.execId;
        o.updatedAt = now();

        std::cout << "AUTO-FILL order " << clOrdId << ": " << orderQty << " @ " << price << std::endl;
    } else {
        o.status = "PENDING_MANUAL";
        o.updatedAt = now();

        std::cout << "MANUAL-HOLD order " << clOrdId << ": " << orderQty << " @ " << price
                  << " (awaiting operator)" << std::endl;
    }

    store_.addOrUpdate(o);
    return result;
}

bool Matcher::matchOrder(const std::string& clOrdId, double price, double qty) {
    Order o;
    if (!store_.get(clOrdId, o)) return false;
    if (o.status != "PENDING_MANUAL") return false;

    double matchQty = (qty > 0) ? qty : o.orderQty;
    double matchPrice = (price > 0) ? price : o.price;

    std::string execId = genExecID();

    o.execId = execId;
    o.status = "FILLED";
    o.cumQty = matchQty;
    o.avgPx = matchPrice;
    o.lastShares = matchQty;
    o.lastPx = matchPrice;
    o.updatedAt = now();

    store_.addOrUpdate(o);
    std::cout << "MANUAL-MATCH order " << clOrdId << ": " << matchQty << " @ " << matchPrice << std::endl;
    return true;
}

bool Matcher::rejectOrder(const std::string& clOrdId, const std::string& reason) {
    Order o;
    if (!store_.get(clOrdId, o)) return false;
    if (o.status != "PENDING_MANUAL") return false;

    o.status = "REJECTED";
    o.updatedAt = now();

    store_.addOrUpdate(o);
    std::cout << "MANUAL-REJECT order " << clOrdId << ": " << reason << std::endl;
    return true;
}

bool Matcher::cancelOrder(const std::string& clOrdId) {
    Order o;
    if (!store_.get(clOrdId, o)) return false;

    o.status = "CANCELED";
    o.updatedAt = now();

    store_.addOrUpdate(o);
    std::cout << "CANCEL order " << clOrdId << std::endl;
    return true;
}
