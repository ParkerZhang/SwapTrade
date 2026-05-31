#include "OrderManager.h"
#include "OrderStore.h"
#include <quickfix/Session.h>
#include <quickfix/FieldConvertors.h>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <cstdlib>

OrderManager::OrderManager(OrderStore& store)
    : store_(store) {}

std::string OrderManager::timestamp() {
    auto now = std::time(nullptr);
    std::tm* tm = std::gmtime(&now);
    std::ostringstream os;
    os << std::put_time(tm, "%Y-%m-%dT%H:%M:%SZ");
    return os.str();
}

void OrderManager::onCreate(const FIX::SessionID& sessionID) {
    std::cout << "Session created: " << sessionID << std::endl;
}

void OrderManager::onLogon(const FIX::SessionID& sessionID) {
    std::cout << "Logon: " << sessionID << std::endl;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sessionID_ = sessionID;
        loggedOn_ = true;
    }
    logonCv_.notify_all();
}

void OrderManager::onLogout(const FIX::SessionID& sessionID) {
    std::cout << "Logout: " << sessionID << std::endl;
    std::lock_guard<std::mutex> lock(mutex_);
    loggedOn_ = false;
}

void OrderManager::toAdmin(FIX::Message&, const FIX::SessionID&) {}
void OrderManager::fromAdmin(const FIX::Message&, const FIX::SessionID&) {}

void OrderManager::toApp(FIX::Message& message, const FIX::SessionID& sessionID) {
    try {
        FIX::PossDupFlag possDupFlag;
        message.getHeader().getField(possDupFlag);
        if (possDupFlag) throw FIX::DoNotSend();
    } catch (FIX::FieldNotFound&) {}
    std::cout << "OUT: " << message << std::endl;
}

void OrderManager::fromApp(const FIX::Message& message, const FIX::SessionID& sessionID) {
    std::cout << "IN: " << message << std::endl;
    crack(message, sessionID);
}

void OrderManager::onMessage(const FIX42::ExecutionReport& msg, const FIX::SessionID& sessionID) {
    FIX::ClOrdID clOrdID;
    FIX::OrderID orderID;
    FIX::ExecID execID;
    FIX::OrdStatus ordStatus;
    FIX::Symbol symbol;
    FIX::Side side;
    FIX::CumQty cumQty;
    FIX::AvgPx avgPx;

    msg.get(clOrdID);
    msg.get(orderID);
    msg.get(execID);
    msg.get(ordStatus);
    msg.get(symbol);
    msg.get(side);
    try { msg.get(cumQty); } catch (FIX::FieldNotFound&) {}
    try { msg.get(avgPx); } catch (FIX::FieldNotFound&) {}

    std::string statusStr;
    switch (ordStatus) {
        case FIX::OrdStatus_NEW:              statusStr = "NEW"; break;
        case FIX::OrdStatus_PARTIALLY_FILLED: statusStr = "PARTIALLY_FILLED"; break;
        case FIX::OrdStatus_FILLED:           statusStr = "FILLED"; break;
        case FIX::OrdStatus_CANCELED:         statusStr = "CANCELED"; break;
        case FIX::OrdStatus_REJECTED:         statusStr = "REJECTED"; break;
        default:                              statusStr = std::string(1, ordStatus); break;
    }

    Order order;
    order.clOrdId = clOrdID.getValue();
    order.symbol = symbol.getValue();
    order.side = std::string(1, side.getValue());
    order.orderQty = 0;
    order.price = 0;
    order.ordType = "";
    order.status = statusStr;
    order.cumQty = cumQty;
    order.avgPx = avgPx;
    order.orderId = orderID.getValue();
    order.execId = execID.getValue();

    Order existing;
    if (store_.get(clOrdID.getValue(), existing)) {
        order.symbol = existing.symbol;
        order.side = existing.side;
        order.orderQty = existing.orderQty;
        order.price = existing.price;
        order.ordType = existing.ordType;
        order.createdAt = existing.createdAt;
    } else {
        order.createdAt = timestamp();
    }
    order.updatedAt = timestamp();

    store_.addOrUpdate(order);
    std::cout << "Order " << clOrdID.getValue() << " updated: status=" << statusStr
              << " cumQty=" << cumQty << " avgPx=" << avgPx << std::endl;
}

void OrderManager::waitForLogon() {
    std::unique_lock<std::mutex> lock(mutex_);
    logonCv_.wait_for(lock, std::chrono::seconds(10), [this] { return loggedOn_; });
}

std::string OrderManager::sendOrder(const std::string& symbol, const std::string& side,
                                    double orderQty, double price, const std::string& ordType) {
    if (!loggedOn_) {
        throw std::runtime_error("Not connected to Executor");
    }

    std::ostringstream clId;
    clId << "OM" << std::rand() % 100000;
    FIX::ClOrdID clOrdID(clId.str());

    char sideChar = '1';
    if (side == "BUY" || side == "1") sideChar = '1';
    else if (side == "SELL" || side == "2") sideChar = '2';

    char ordTypeChar = '2';
    if (ordType == "MARKET" || ordType == "1") ordTypeChar = '1';
    else if (ordType == "LIMIT" || ordType == "2") ordTypeChar = '2';

    FIX42::NewOrderSingle order(
        clOrdID,
        FIX::HandlInst('1'),
        FIX::Symbol(symbol),
        FIX::Side(sideChar),
        FIX::TransactTime(),
        FIX::OrdType(ordTypeChar)
    );

    order.set(FIX::OrderQty(orderQty));
    if (ordTypeChar == '2') {
        order.set(FIX::Price(price));
    }
    order.set(FIX::TimeInForce(FIX::TimeInForce_DAY));

    FIX::Session::sendToTarget(order, sessionID_);
    std::cout << "Sent NewOrderSingle: " << order << std::endl;

    Order o;
    o.clOrdId = clOrdID.getValue();
    o.symbol = symbol;
    o.side = std::string(1, sideChar);
    o.orderQty = orderQty;
    o.price = price;
    o.ordType = (ordTypeChar == '1') ? "MARKET" : "LIMIT";
    o.status = "PENDING_NEW";
    o.cumQty = 0;
    o.avgPx = 0;
    o.createdAt = timestamp();
    o.updatedAt = o.createdAt;
    store_.addOrUpdate(o);

    return clOrdID.getValue();
}
