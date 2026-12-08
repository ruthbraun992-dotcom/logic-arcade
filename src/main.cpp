#include "crow.h"
#include <unordered_set>
#include <mutex>

int main() {
    crow::SimpleApp app;
    std::unordered_set<crow::websocket::connection*> clients;
    std::mutex clients_mutex;

    CROW_ROUTE(app, "/")([] {
        crow::response res;
        res.set_static_file_info("static/index.html");
        return res;
    });

    CROW_WEBSOCKET_ROUTE(app, "/ws")
        .onopen([&](crow::websocket::connection& conn) {
            std::lock_guard<std::mutex> lock(clients_mutex);
            clients.insert(&conn);
            CROW_LOG_INFO << "connected, total=" << clients.size();
        })
        .onclose([&](crow::websocket::connection& conn,
                     const std::string&, uint16_t) {
            std::lock_guard<std::mutex> lock(clients_mutex);
            clients.erase(&conn);
            CROW_LOG_INFO << "closed, total=" << clients.size();
        })
        .onmessage([&](crow::websocket::connection&,
                       const std::string& data, bool is_binary) {
            std::lock_guard<std::mutex> lock(clients_mutex);
            CROW_LOG_INFO << "msg: " << data;
            if (is_binary) return;
            for (auto* c : clients) c->send_text(data);
        });

    app.bindaddr("127.0.0.1").port(8080).run();
}