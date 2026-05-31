#include "OrderStore.h"
#include <sstream>
#include <algorithm>

void OrderStore::addOrUpdate(const Order& order) {
    std::lock_guard<std::mutex> lock(mutex_);
    orders_[order.clOrdId] = order;
}

bool OrderStore::get(const std::string& clOrdId, Order& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = orders_.find(clOrdId);
    if (it == orders_.end()) return false;
    out = it->second;
    return true;
}

std::vector<Order> OrderStore::getAll() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Order> result;
    for (const auto& pair : orders_) {
        result.push_back(pair.second);
    }
    return result;
}

std::vector<Order> OrderStore::getByStatus(const std::string& status) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Order> result;
    for (const auto& pair : orders_) {
        if (pair.second.status == status) {
            result.push_back(pair.second);
        }
    }
    return result;
}

std::string OrderStore::escapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c;
        }
    }
    return out;
}

std::string OrderStore::toJson() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream os;
    os << "[";
    bool first = true;
    for (const auto& pair : orders_) {
        const auto& o = pair.second;
        if (!first) os << ",";
        first = false;
        os << "{"
           << "\"clOrdId\":\"" << escapeJson(o.clOrdId) << "\","
           << "\"symbol\":\"" << escapeJson(o.symbol) << "\","
           << "\"side\":\"" << escapeJson(o.side) << "\","
           << "\"orderQty\":" << o.orderQty << ","
           << "\"price\":" << o.price << ","
           << "\"ordType\":\"" << escapeJson(o.ordType) << "\","
           << "\"status\":\"" << escapeJson(o.status) << "\","
           << "\"cumQty\":" << o.cumQty << ","
           << "\"avgPx\":" << o.avgPx << ","
           << "\"lastShares\":" << o.lastShares << ","
           << "\"lastPx\":" << o.lastPx << ","
           << "\"orderId\":\"" << escapeJson(o.orderId) << "\","
           << "\"execId\":\"" << escapeJson(o.execId) << "\","
           << "\"senderCompId\":\"" << escapeJson(o.senderCompId) << "\","
           << "\"sessionId\":\"" << escapeJson(o.sessionId) << "\","
           << "\"createdAt\":\"" << escapeJson(o.createdAt) << "\","
           << "\"updatedAt\":\"" << escapeJson(o.updatedAt) << "\""
           << "}";
    }
    os << "]";
    return os.str();
}
