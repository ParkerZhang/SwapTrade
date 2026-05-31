#include "ExecutorApp.h"
#include "OrderStore.h"
#include "Matcher.h"

#include <quickfix/Session.h>
#include <quickfix/FieldConvertors.h>
#include <iostream>
#include <ctime>
#include <sstream>
#include <iomanip>

ExecutorApp::ExecutorApp(OrderStore& store, Matcher& matcher)
    : store_(store), matcher_(matcher) {}

std::string ExecutorApp::timestamp() {
    auto t = std::time(nullptr);
    std::tm* tm = std::gmtime(&t);
    std::ostringstream os;
    os << std::put_time(tm, "%Y-%m-%dT%H:%M:%SZ");
    return os.str();
}

FIX42::ExecutionReport ExecutorApp::buildReport(
    const std::string& clOrdId, const std::string& orderId, const std::string& execId,
    const std::string& ordStatus, const std::string& symbol, char side,
    double orderQty, double cumQty, double avgPx, double lastShares, double lastPx) {

    FIX42::ExecutionReport report(
        FIX::OrderID(orderId),
        FIX::ExecID(execId),
        FIX::ExecTransType(FIX::ExecTransType_NEW),
        FIX::ExecType(ordStatus == "FILLED" ? FIX::ExecType_FILL :
                       ordStatus == "NEW" ? FIX::ExecType_NEW :
                       ordStatus == "REJECTED" ? FIX::ExecType_REJECTED :
                       ordStatus == "CANCELED" ? FIX::ExecType_CANCELED :
                       FIX::ExecType_NEW),
        FIX::OrdStatus(ordStatus == "FILLED" ? FIX::OrdStatus_FILLED :
                        ordStatus == "NEW" ? FIX::OrdStatus_NEW :
                        ordStatus == "REJECTED" ? FIX::OrdStatus_REJECTED :
                        ordStatus == "CANCELED" ? FIX::OrdStatus_CANCELED :
                        ordStatus == "PENDING_MANUAL" ? FIX::OrdStatus_NEW :
                        FIX::OrdStatus_NEW),
        FIX::Symbol(symbol),
        FIX::Side(side),
        FIX::LeavesQty(orderQty - cumQty),
        FIX::CumQty(cumQty),
        FIX::AvgPx(avgPx));

    report.set(FIX::ClOrdID(clOrdId));
    report.set(FIX::OrderQty(orderQty));
    report.set(FIX::LastShares(lastShares));
    report.set(FIX::LastPx(lastPx));

    return report;
}

void ExecutorApp::onCreate(const FIX::SessionID& sessionID) {
    std::cout << "Session created: " << sessionID << std::endl;
}

void ExecutorApp::onLogon(const FIX::SessionID& sessionID) {
    std::cout << "Logon: " << sessionID << std::endl;
}

void ExecutorApp::onLogout(const FIX::SessionID& sessionID) {
    std::cout << "Logout: " << sessionID << std::endl;
}

void ExecutorApp::toAdmin(FIX::Message&, const FIX::SessionID&) {}
void ExecutorApp::fromAdmin(const FIX::Message&, const FIX::SessionID&) {}

void ExecutorApp::toApp(FIX::Message& message, const FIX::SessionID& sessionID) {
    try {
        FIX::PossDupFlag pdf;
        message.getHeader().getField(pdf);
        if (pdf) throw FIX::DoNotSend();
    } catch (FIX::FieldNotFound&) {}
    std::cout << "OUT: " << message << std::endl;
}

void ExecutorApp::fromApp(const FIX::Message& message, const FIX::SessionID& sessionID) {
    std::cout << "IN: " << message << std::endl;
    crack(message, sessionID);
}

void ExecutorApp::onMessage(const FIX42::NewOrderSingle& msg, const FIX::SessionID& sessionID) {
    FIX::ClOrdID clOrdID;
    FIX::Symbol symbol;
    FIX::Side side;
    FIX::OrdType ordType;
    FIX::OrderQty orderQty;
    FIX::Price price;

    msg.get(clOrdID);
    msg.get(symbol);
    msg.get(side);
    msg.get(ordType);
    msg.get(orderQty);
    msg.get(price);

    std::string clOrdId = clOrdID.getValue();
    std::string sym = symbol.getValue();
    std::string sideStr(1, side.getValue());

    if (ordType != FIX::OrdType_LIMIT && ordType != FIX::OrdType_MARKET) {
        throw FIX::IncorrectTagValue(ordType.getTag());
    }

    std::cout << "Received order: " << sym << " " << (sideStr == "1" ? "BUY" : "SELL")
              << " " << orderQty.getValue() << " @ " << price.getValue()
              << " session=" << sessionID
              << " target=" << sessionID.getTargetCompID().getString()
              << " sender=" << sessionID.getSenderCompID().getString() << std::endl;

    Order o;
    o.clOrdId = clOrdId;
    o.symbol = sym;
    o.side = sideStr;
    o.orderQty = orderQty.getValue();
    o.price = price.getValue();
    o.ordType = (ordType == FIX::OrdType_LIMIT) ? "LIMIT" : "MARKET";
    o.senderCompId = sessionID.getTargetCompID().getString();
    o.sessionId = sessionID.toString();
    o.createdAt = timestamp();
    o.updatedAt = o.createdAt;
    store_.addOrUpdate(o);

    MatchResult mr = matcher_.processNewOrder(clOrdId, orderQty.getValue(), price.getValue(), sessionID);

    if (matcher_.getMode() == Matcher::AUTO) {
        auto report = buildReport(clOrdId, mr.orderId, mr.execId, mr.status,
                                  sym, side.getValue(), orderQty.getValue(),
                                  mr.cumQty, mr.avgPx, mr.lastShares, mr.lastPx);
        FIX::Session::sendToTarget(report, sessionID);
    } else {
        std::string ackExecId = matcher_.genExecID();
        auto report = buildReport(clOrdId, mr.orderId, ackExecId, "NEW",
                                  sym, side.getValue(), orderQty.getValue(), 0, 0, 0, 0);
        FIX::Session::sendToTarget(report, sessionID);

        PendingOrder po;
        po.message = msg;
        po.sessionID = sessionID;
        {
            std::lock_guard<std::mutex> lock(pendingMutex_);
            pendingOrders_[clOrdId] = po;
        }
    }
}

void ExecutorApp::sendExecReport(const std::string& clOrdId, const std::string& status,
                                 const FIX::SessionID& sessionID) {
    Order o;
    if (!store_.get(clOrdId, o)) return;

    std::string execId = matcher_.genExecID();

    char sideChar = o.side.empty() ? '1' : o.side[0];
    auto report = buildReport(clOrdId, o.orderId, execId, status,
                              o.symbol, sideChar, o.orderQty,
                              o.cumQty, o.avgPx, o.lastShares, o.lastPx);
    FIX::Session::sendToTarget(report, sessionID);
}

void ExecutorApp::resendPendingReport(const std::string& clOrdId) {
    Order o;
    if (!store_.get(clOrdId, o)) return;

    std::lock_guard<std::mutex> lock(pendingMutex_);
    auto it = pendingOrders_.find(clOrdId);
    if (it == pendingOrders_.end()) return;

    sendExecReport(clOrdId, o.status, it->second.sessionID);
    pendingOrders_.erase(it);
}
