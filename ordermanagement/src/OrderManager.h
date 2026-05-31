#pragma once

#include <quickfix/Application.h>
#include <quickfix/MessageCracker.h>
#include <quickfix/fix42/NewOrderSingle.h>
#include <quickfix/fix42/ExecutionReport.h>
#include <quickfix/SessionID.h>
#include <string>
#include <mutex>
#include <condition_variable>

class OrderStore;

class OrderManager : public FIX::Application, public FIX::MessageCracker {
public:
    explicit OrderManager(OrderStore& store);

    void onCreate(const FIX::SessionID& sessionID) override;
    void onLogon(const FIX::SessionID& sessionID) override;
    void onLogout(const FIX::SessionID& sessionID) override;
    void toAdmin(FIX::Message& message, const FIX::SessionID& sessionID) override;
    void fromAdmin(const FIX::Message& message, const FIX::SessionID& sessionID) override;
    void toApp(FIX::Message& message, const FIX::SessionID& sessionID) override;
    void fromApp(const FIX::Message& message, const FIX::SessionID& sessionID) override;

    void onMessage(const FIX42::ExecutionReport& msg, const FIX::SessionID& sessionID);

    std::string sendOrder(const std::string& symbol, const std::string& side,
                          double orderQty, double price, const std::string& ordType);

    bool isLoggedOn() const { return loggedOn_; }
    void waitForLogon();

private:
    OrderStore& store_;
    FIX::SessionID sessionID_;
    bool loggedOn_ = false;
    mutable std::mutex mutex_;
    std::condition_variable logonCv_;

    static std::string timestamp();
};
