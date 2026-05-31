#pragma once

#include <map>
#include <mutex>
#include <string>
#include <vector>

struct Order {
    std::string clOrdId;
    std::string symbol;
    std::string side;
    double orderQty = 0;
    double price = 0;
    std::string ordType;
    std::string status;
    double cumQty = 0;
    double avgPx = 0;
    double lastShares = 0;
    double lastPx = 0;
    std::string orderId;
    std::string execId;
    std::string senderCompId;
    std::string sessionId;
    std::string createdAt;
    std::string updatedAt;
};

class OrderStore {
public:
    void addOrUpdate(const Order& order);
    bool get(const std::string& clOrdId, Order& out) const;
    std::vector<Order> getAll() const;
    std::vector<Order> getByStatus(const std::string& status) const;
    std::string toJson() const;

    static std::string escapeJson(const std::string& s);

private:
    mutable std::mutex mutex_;
    std::map<std::string, Order> orders_;
};
