#pragma once
#include <array>
#include <chrono>
#include <optional>
#include <string>
#include <vector>
#include "protocol.hpp"
#include "tictactoe.hpp"

using ConnectionId = int;

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
inline constexpr std::chrono::minutes kSeatHoldDuration{10};
struct Outgoing {
    ConnectionId target;
    std::string text;
};

class Room {
public:
    std::vector<Outgoing> handleMessage(ConnectionId sender, const std::string& text);
    std::vector<Outgoing> handleDisconnect(ConnectionId connection, TimePoint now = Clock::now());
    std::vector<Outgoing> handleRejoin(ConnectionId sender, const std::string& token);
    std::vector<Outgoing> releaseExpiredSeats(TimePoint now);
    bool isSeated(ConnectionId connection) const;
    std::vector<Outgoing> handleJoin(ConnectionId sender, const JoinRequest& request);
    std::vector<Outgoing> handleMove(ConnectionId sender, const MoveRequest& request);
    bool bothSeatsTaken() const;
    bool isEmpty() const;
    
private:
    struct Seat {
        ConnectionId connection;
        std::string displayName;
        std::string token;
        bool connected = true;
        TimePoint disconnectedAt;
    };

        std::optional<int> seatOf(ConnectionId connection) const;
    bool bothPlayersConnected() const; 
    std::vector<Outgoing> stateForAllPlayers() const;
    
    std::array<std::optional<Seat>, 2> seats_;
    TicTacToe game_;
};