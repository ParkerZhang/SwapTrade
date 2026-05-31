#pragma once

#include <quickfix/Application.h>
#include <quickfix/MessageCracker.h>
#include <quickfix/fix42/NewOrderSingle.h>
#include <quickfix/fix42/ExecutionReport.h>
#include <quickfix/SessionID.h>

#include <functional>
#include <string>
#include <map>
#include <mutex>

class OrderStore;
class Matcher;

struct PendingOrder {
    FIX42::NewOrderSingle message;
    FIX::SessionID sessionID;
};

class ExecutorApp : public FIX::Application, public FIX::MessageCracker {
public:
    using SendReportFn = std::function<void(const FIX42::ExecutionReport&, const FIX::SessionID&)>;

    ExecutorApp(OrderStore& store, Matcher& matcher);

    void setSendReportFn(SendReportFn fn) { sendReport_ = fn; }

    void onCreate(const FIX::SessionID& sessionID) override;
    void onLogon(const FIX::SessionID& sessionID) override;
    void onLogout(const FIX::SessionID& sessionID) override;
    void toAdmin(FIX::Message&, const FIX::SessionID&) override;
    void fromAdmin(const FIX::Message&, const FIX::SessionID&) override;
    void toApp(FIX::Message&, const FIX::SessionID&) override;
    void fromApp(const FIX::Message&, const FIX::SessionID&) override;

    void onMessage(const FIX42::NewOrderSingle& msg, const FIX::SessionID& sessionID);

    void sendExecReport(const std::string& clOrdId, const std::string& status,
                        const FIX::SessionID& sessionID);

    void resendPendingReport(const std::string& clOrdId);

private:
    OrderStore& store_;
    Matcher& matcher_;
    std::map<std::string, PendingOrder> pendingOrders_;
    std::mutex pendingMutex_;
    SendReportFn sendReport_;

    static std::string timestamp();

    FIX42::ExecutionReport buildReport(const std::string& clOrdId, const std::string& orderId,
                                       const std::string& execId, const std::string& ordStatus,
                                       const std::string& symbol, char side,
                                       double orderQty, double cumQty, double avgPx,
                                       double lastShares, double lastPx);
};
