#include <quickfix/config.h>
#include <quickfix/FileStore.h>
#include <quickfix/SocketAcceptor.h>
#include <quickfix/SessionSettings.h>
#include <quickfix/Log.h>
#include <httplib.h>

#include "ExecutorApp.h"
#include "OrderStore.h"
#include "Matcher.h"

#include <iostream>
#include <memory>
#include <string>
#include <csignal>

static httplib::Server* globalServer = nullptr;

void signalHandler(int) {
    std::cout << "\nShutting down..." << std::endl;
    if (globalServer) globalServer->stop();
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "usage: " << argv[0] << " CONFIG_FILE" << std::endl;
        return 1;
    }

    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    try {
        FIX::SessionSettings settings(argv[1]);

        OrderStore store;
        Matcher matcher(store);
        ExecutorApp application(store, matcher);

        FIX::FileStoreFactory storeFactory(settings);
        FIX::ScreenLogFactory logFactory(settings);

        std::unique_ptr<FIX::Acceptor> acceptor(
            new FIX::SocketAcceptor(application, storeFactory, settings, logFactory));

        acceptor->start();
        std::cout << "ExecutorManagement FIX acceptor on port 5001" << std::endl;
        std::cout << "Match mode: AUTO (default)" << std::endl;
        std::cout << "Starting HTTP server on port 8081..." << std::endl;

        httplib::Server svr;
        globalServer = &svr;

        svr.Get("/api/mode", [&](const httplib::Request&, httplib::Response& res) {
            res.set_content(R"({"mode":")" + matcher.modeStr() + R"("})", "application/json");
        });

        svr.Post("/api/mode", [&](const httplib::Request& req, httplib::Response& res) {
            auto modePos = req.body.find("\"mode\"");
            if (modePos == std::string::npos) {
                res.status = 400;
                res.set_content(R"({"error":"Missing mode"})", "application/json");
                return;
            }
            auto colon = req.body.find(':', modePos);
            auto start = req.body.find('"', colon + 1);
            auto end = req.body.find('"', start + 1);
            std::string mode = req.body.substr(start + 1, end - start - 1);

            if (mode == "AUTO") matcher.setMode(Matcher::AUTO);
            else if (mode == "MANUAL") matcher.setMode(Matcher::MANUAL);
            else {
                res.status = 400;
                res.set_content(R"({"error":"Invalid mode, use AUTO or MANUAL"})", "application/json");
                return;
            }
            res.set_content(R"({"mode":")" + matcher.modeStr() + R"("})", "application/json");
        });

        svr.Get("/api/orders", [&](const httplib::Request&, httplib::Response& res) {
            res.set_content(store.toJson(), "application/json");
        });

        svr.Post("/api/orders/match", [&](const httplib::Request& req, httplib::Response& res) {
            auto clPos = req.body.find("\"clOrdId\"");
            auto pricePos = req.body.find("\"price\"");
            auto qtyPos = req.body.find("\"qty\"");

            std::string clOrdId;
            double price = 0, qty = 0;

            auto extractStr = [&](size_t pos) -> std::string {
                auto colon = req.body.find(':', pos);
                if (colon == std::string::npos) return "";
                auto start = req.body.find('"', colon + 1);
                if (start == std::string::npos) return "";
                auto end = req.body.find('"', start + 1);
                if (end == std::string::npos) return "";
                return req.body.substr(start + 1, end - start - 1);
            };
            auto extractNum = [&](size_t pos) -> double {
                auto colon = req.body.find(':', pos);
                if (colon == std::string::npos) return 0;
                auto start = req.body.find_first_of("0123456789", colon + 1);
                if (start == std::string::npos) return 0;
                auto end = req.body.find_first_not_of("0123456789.", start);
                if (end == std::string::npos) end = req.body.size();
                return std::stod(req.body.substr(start, end - start));
            };

            if (clPos != std::string::npos) clOrdId = extractStr(clPos);
            if (pricePos != std::string::npos) price = extractNum(pricePos);
            if (qtyPos != std::string::npos) qty = extractNum(qtyPos);

            if (clOrdId.empty()) {
                res.status = 400;
                res.set_content(R"({"error":"Missing clOrdId"})", "application/json");
                return;
            }

            if (!matcher.matchOrder(clOrdId, price, qty)) {
                res.status = 400;
                res.set_content(R"({"error":"Order not found or not in PENDING_MANUAL state"})", "application/json");
                return;
            }

            Order o;
            store.get(clOrdId, o);
            {
                FIX::SessionID sid(
                    FIX::BeginString("FIX.4.2"),
                    FIX::SenderCompID("EXECUTOR"),
                    FIX::TargetCompID(o.senderCompId));
                application.sendExecReport(clOrdId, "FILLED", sid);
            }
            application.resendPendingReport(clOrdId);

            res.set_content(R"({"status":"matched","clOrdId":")" + OrderStore::escapeJson(clOrdId) + R"("})", "application/json");
        });

        svr.Post("/api/orders/reject", [&](const httplib::Request& req, httplib::Response& res) {
            auto clPos = req.body.find("\"clOrdId\"");
            auto reasonPos = req.body.find("\"reason\"");
            std::string clOrdId, reason;

            auto extractStr = [&](size_t pos) -> std::string {
                auto colon = req.body.find(':', pos);
                if (colon == std::string::npos) return "";
                auto start = req.body.find('"', colon + 1);
                if (start == std::string::npos) return "";
                auto end = req.body.find('"', start + 1);
                if (end == std::string::npos) return "";
                return req.body.substr(start + 1, end - start - 1);
            };

            if (clPos != std::string::npos) clOrdId = extractStr(clPos);
            if (reasonPos != std::string::npos) reason = extractStr(reasonPos);

            if (clOrdId.empty()) {
                res.status = 400;
                res.set_content(R"({"error":"Missing clOrdId"})", "application/json");
                return;
            }

            if (!matcher.rejectOrder(clOrdId, reason)) {
                res.status = 400;
                res.set_content(R"({"error":"Order not found or not in PENDING_MANUAL state"})", "application/json");
                return;
            }

            Order o;
            store.get(clOrdId, o);
            {
                FIX::SessionID sid(
                    FIX::BeginString("FIX.4.2"),
                    FIX::SenderCompID("EXECUTOR"),
                    FIX::TargetCompID(o.senderCompId));
                application.sendExecReport(clOrdId, "REJECTED", sid);
            }
            application.resendPendingReport(clOrdId);

            res.set_content(R"({"status":"rejected","clOrdId":")" + OrderStore::escapeJson(clOrdId) + R"("})", "application/json");
        });

        svr.set_mount_point("/", "/home/src/ExecutorManagement/web");
        svr.set_error_handler([](const httplib::Request&, httplib::Response& res) {
            if (res.status == 404) {
                res.set_content("<h1>404 Not Found</h1>", "text/html");
            }
        });

        std::cout << "ExecutorManagement UI: http://localhost:8081" << std::endl;
        svr.listen("0.0.0.0", 8081);

        acceptor->stop();
        return 0;

    } catch (std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
}
