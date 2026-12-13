#include "crow.h"
#include <mutex>
#include <atomic>
#include <chrono>
#include <thread>
#include <unordered_map>
#include "room_manager.hpp"

int main() {
    crow::SimpleApp app;
    std::mutex stateMutex;
    RoomManager roomManager;
    int nextConnectionId = 0;
    std::unordered_map<crow::websocket::connection*, ConnectionId> idByConnection;
    std::unordered_map<ConnectionId, crow::websocket::connection*> connectionById;

    auto deliver = [&](const std::vector<Outgoing>& outgoing) {
        for (const Outgoing& message : outgoing) {
            auto found = connectionById.find(message.target);
            if (found != connectionById.end()) found->second->send_text(message.text);
        }
    };

    CROW_ROUTE(app, "/")([] {
        crow::response res;
        res.set_static_file_info("static/index.html");
        return res;
    });

    CROW_WEBSOCKET_ROUTE(app, "/ws")
        .onopen([&](crow::websocket::connection& conn) {
            std::lock_guard<std::mutex> lock(stateMutex);
            ConnectionId id = nextConnectionId++;
            idByConnection[&conn] = id;
            connectionById[id] = &conn;
            CROW_LOG_INFO << "connected, id=" << id << ", total=" << connectionById.size();
        })
        .onclose([&](crow::websocket::connection& conn, const std::string&, uint16_t) {
            std::lock_guard<std::mutex> lock(stateMutex);
            auto found = idByConnection.find(&conn);
            if (found == idByConnection.end()) return;
            ConnectionId id = found->second;
            idByConnection.erase(found);
            connectionById.erase(id);
            CROW_LOG_INFO << "closed, id=" << id << ", total=" << connectionById.size();
            deliver(roomManager.handleDisconnect(id));
        })
        .onmessage([&](crow::websocket::connection& conn, const std::string& data, bool isBinary) {
            if (isBinary) return;
            std::lock_guard<std::mutex> lock(stateMutex);
            auto found = idByConnection.find(&conn);
            if (found == idByConnection.end()) return;
            CROW_LOG_INFO << "msg from " << found->second << ": " << data;
            deliver(roomManager.handleMessage(found->second, data));        });

    std::atomic<bool> stopSweeper{false};
    std::thread sweeper([&] {
        while (!stopSweeper) {
            std::this_thread::sleep_for(std::chrono::seconds(5));
            std::lock_guard<std::mutex> lock(stateMutex);
            deliver(roomManager.sweepExpiredSeats());
        }
    });

    app.bindaddr("127.0.0.1").port(8080).run();

    stopSweeper = true;
    sweeper.join();
}