#pragma once
#include <array>
#include <optional>
#include <string>
#include <vector>
#include "protocol.hpp"
#include "tictactoe.hpp"

using ConnectionId = int;

struct Outgoing {
    ConnectionId target;
    std::string text;
};

class Room {
public:
    std::vector<Outgoing> handleMessage(ConnectionId sender, const std::string& text);
    std::vector<Outgoing> handleDisconnect(ConnectionId connection);
    std::vector<Outgoing> handleJoin(ConnectionId sender, const JoinRequest& request);
    std::vector<Outgoing> handleMove(ConnectionId sender, const MoveRequest& request);
    bool bothSeatsTaken() const;
    bool isEmpty() const;
    
private:
    struct Seat {
        ConnectionId connection;
        std::string displayName;
    };

    std::optional<int> seatOf(ConnectionId connection) const;
    std::vector<Outgoing> stateForAllPlayers() const;
    
    std::array<std::optional<Seat>, 2> seats_;
    TicTacToe game_;
};