#include <quickfix/config.h>
#include <quickfix/FileStore.h>
#include <quickfix/SocketInitiator.h>
#include <quickfix/SessionSettings.h>
#include <quickfix/Log.h>

#include <httplib.h>

#include "SwapOrderApp.h"
#include "OrderStore.h"

#include <iostream>
#include <memory>
#include <string>
#include <thread>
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
        SwapOrderApp application(store);

        FIX::FileStoreFactory storeFactory(settings);
        FIX::ScreenLogFactory logFactory(settings);

        std::unique_ptr<FIX::Initiator> initiator(
            new FIX::SocketInitiator(application, storeFactory, settings, logFactory));

        initiator->start();
        std::cout << "Waiting for FIX logon to OrderMatch..." << std::endl;
        application.waitForLogon();

        if (!application.isLoggedOn()) {
            std::cerr << "Failed to logon to OrderMatch. Check that ordermatch is running on port 5002." << std::endl;
            initiator->stop();
            return 1;
        }

        std::cout << "FIX logon successful. Starting HTTP server on port 8082..." << std::endl;

        httplib::Server svr;
        globalServer = &svr;

        svr.Post("/api/orders", [&](const httplib::Request& req, httplib::Response& res) {
            try {
                auto data = req.body;
                auto symbolPos = data.find("\"symbol\"");
                auto sidePos = data.find("\"side\"");
                auto qtyPos = data.find("\"orderQty\"");
                auto pricePos = data.find("\"price\"");

                std::string symbol, side;
                double qty = 0, price = 0;

                auto extractStr = [&](const std::string& data, size_t pos) -> std::string {
                    auto colon = data.find(':', pos);
                    if (colon == std::string::npos) return "";
                    auto start = data.find('"', colon + 1);
                    if (start == std::string::npos) return "";
                    auto end = data.find('"', start + 1);
                    if (end == std::string::npos) return "";
                    return data.substr(start + 1, end - start - 1);
                };

                auto extractNum = [&](const std::string& data, size_t pos) -> double {
                    auto colon = data.find(':', pos);
                    if (colon == std::string::npos) return 0;
                    auto start = data.find_first_of("0123456789", colon + 1);
                    if (start == std::string::npos) return 0;
                    auto end = data.find_first_not_of("0123456789.", start);
                    if (end == std::string::npos) end = data.size();
                    return std::stod(data.substr(start, end - start));
                };

                if (symbolPos != std::string::npos) symbol = extractStr(data, symbolPos);
                if (sidePos != std::string::npos) side = extractStr(data, sidePos);
                if (qtyPos != std::string::npos) qty = extractNum(data, qtyPos);
                if (pricePos != std::string::npos) price = extractNum(data, pricePos);

                if (symbol.empty() || qty <= 0 || price <= 0) {
                    res.status = 400;
                    res.set_content(R"({"error":"symbol, orderQty, and price (>0) required"})", "application/json");
                    return;
                }

                std::string clOrdId;
                try {
                    clOrdId = application.sendOrder(symbol, side, qty, price);
                } catch (const std::exception& e) {
                    res.status = 503;
                    res.set_content(R"({"error":")" + store.escapeJson(e.what()) + R"("})", "application/json");
                    return;
                }

                res.set_content(R"({"clOrdId":")" + clOrdId + R"(","status":"PENDING_NEW"})", "application/json");
            } catch (...) {
                res.status = 500;
                res.set_content(R"({"error":"Internal error"})", "application/json");
            }
        });

        svr.Post("/api/orders/cancel", [&](const httplib::Request& req, httplib::Response& res) {
            try {
                auto data = req.body;
                auto idPos = data.find("\"clOrdId\"");
                auto symbolPos = data.find("\"symbol\"");
                auto sidePos = data.find("\"side\"");

                auto extractStr = [&](const std::string& data, size_t pos) -> std::string {
                    auto colon = data.find(':', pos);
                    if (colon == std::string::npos) return "";
                    auto start = data.find('"', colon + 1);
                    if (start == std::string::npos) return "";
                    auto end = data.find('"', start + 1);
                    if (end == std::string::npos) return "";
                    return data.substr(start + 1, end - start - 1);
                };

                std::string clOrdId = (idPos != std::string::npos) ? extractStr(data, idPos) : "";
                std::string symbol = (symbolPos != std::string::npos) ? extractStr(data, symbolPos) : "";
                std::string side = (sidePos != std::string::npos) ? extractStr(data, sidePos) : "";

                if (clOrdId.empty() || symbol.empty() || side.empty()) {
                    res.status = 400;
                    res.set_content(R"({"error":"clOrdId, symbol, side required"})", "application/json");
                    return;
                }

                application.cancelOrder(clOrdId, symbol, side);
                res.set_content(R"({"status":"CANCEL_REQUESTED","clOrdId":")" + clOrdId + R"("})", "application/json");
            } catch (...) {
                res.status = 500;
                res.set_content(R"({"error":"Internal error"})", "application/json");
            }
        });

        svr.Get("/api/orders", [&](const httplib::Request&, httplib::Response& res) {
            res.set_content(store.toJson(), "application/json");
        });

        svr.Get("/api/status", [&](const httplib::Request&, httplib::Response& res) {
            std::string status = application.isLoggedOn() ? R"("connected")" : R"("disconnected")";
            res.set_content(R"({"status":)" + status + R"(,"target":"ORDERMATCH","port":5002})", "application/json");
        });

        svr.set_mount_point("/", "/home/src/SwapOrderMatch/web");
        svr.set_error_handler([](const httplib::Request&, httplib::Response& res) {
            if (res.status == 404) {
                res.set_content("<h1>404 Not Found</h1>", "text/html");
            }
        });

        std::cout << "HTTP server listening on http://0.0.0.0:8082" << std::endl;
        svr.listen("0.0.0.0", 8082);

        initiator->stop();
        return 0;

    } catch (std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
}
