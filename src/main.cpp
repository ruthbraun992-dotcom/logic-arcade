#include "crow.h"
#include <mutex>
#include <atomic>
#include <chrono>
#include <thread>
#include <unordered_map>
#include "room_manager.hpp"
#include <cstdlib>
#include <iostream>
#include <optional>
#include "account_service.hpp"
#include "user_store.hpp"

int main() {
    const char* inviteCodeFromEnvironment = std::getenv("GAMES_INVITE_CODE");
    if (inviteCodeFromEnvironment == nullptr || std::string(inviteCodeFromEnvironment).empty()) {
        std::cerr << "GAMES_INVITE_CODE is not set" << std::endl;
        return 1;
    }
    UserStore userStore("games.db");
    AccountService accountService(userStore, inviteCodeFromEnvironment);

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
    
    auto handleAuthMessage = [&](ConnectionId id, const ClientMessage& message) {
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            if (roomManager.isLoggedIn(id)) {
                deliver({Outgoing{id, makeErrorMessage("already logged in")}});
                return;
            }
        }
        AuthResult result;
        if (message.registerAccount) {
            result = accountService.registerAccount(*message.registerAccount);
        } else if (message.login) {
            result = accountService.login(*message.login);
        } else {
            result = accountService.resumeSession(*message.resumeSession);
        }  

        std::lock_guard<std::mutex> lock(stateMutex);
        if (connectionById.count(id) == 0) return;
        if (!result.username) {
            deliver({Outgoing{id, makeErrorMessage(result.errorReason)}});
            return;
        }
        if (!roomManager.logIn(id, *result.username)) {
            deliver({Outgoing{id, makeErrorMessage("already logged in")}});
            return;
        }
        deliver({Outgoing{id, makeLoggedInMessage(*result.username, result.sessionToken)}});
        deliver(roomManager.resumeSeat(id));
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
            ConnectionId id = -1;
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                auto found = idByConnection.find(&conn);
                if (found == idByConnection.end()) return;
                id = found->second;
            }
            std::optional<ClientMessage> message = parseClientMessage(data);
                        if (message && (message->registerAccount || message->login || message->resumeSession)) {
                CROW_LOG_INFO << "auth message from " << id;
                handleAuthMessage(id, *message);
                return;
            }
            if (message && message->logout) {
                CROW_LOG_INFO << "logout from " << id;
                const bool loggedOut = accountService.logout(*message->logout);
                std::lock_guard<std::mutex> lock(stateMutex);
                if (connectionById.count(id) == 0) return;
                deliver({Outgoing{id, loggedOut ? makeLoggedOutMessage() : makeErrorMessage("server error")}});
                return;
            }
            std::lock_guard<std::mutex> lock(stateMutex);
            if (connectionById.count(id) == 0) return;
            if (message) {
                CROW_LOG_INFO << "msg from " << id << ": " << data;
            } else {
                CROW_LOG_INFO << "unparsed msg from " << id << ", " << data.size() << " bytes";
            }
            deliver(roomManager.handleMessage(id, data));
        });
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