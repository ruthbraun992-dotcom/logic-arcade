#pragma once
#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>
#include "protocol.hpp"
#include "tictactoe.hpp"

using ConnectionId = int;

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
inline constexpr std::chrono::minutes kSeatHoldDuration{10};
inline constexpr std::size_t kMaxSpectators = 10;

struct Outgoing {
    ConnectionId target;
    std::string text;
};

class Room {
public:
    explicit Room(std::string roomId = "");

    std::vector<Outgoing> handleMessage(ConnectionId sender, const std::string& text);
    std::vector<Outgoing> handleDisconnect(ConnectionId connection, TimePoint now = Clock::now());
    std::vector<Outgoing> releaseExpiredSeats(TimePoint now);
    std::vector<Outgoing> handleJoin(ConnectionId sender, const JoinRequest& request);
    std::vector<Outgoing> handleMove(ConnectionId sender, const MoveRequest& request);
    std::vector<Outgoing> reconnectAccount(ConnectionId sender, const std::string& accountName);
    std::vector<Outgoing> addSpectator(ConnectionId sender);
    std::vector<Outgoing> removeSpectator(ConnectionId connection);
    std::vector<Outgoing> seatSpectator(ConnectionId sender, const std::string& accountName);
    std::vector<Outgoing> requestRematch(ConnectionId sender);
    std::vector<Outgoing> requestSwap(ConnectionId sender);
    std::vector<Outgoing> declineRematch(ConnectionId sender);
    std::vector<Outgoing> declineSwap(ConnectionId sender);
    std::vector<Outgoing> leaveSeat(ConnectionId connection);
    bool hasSeatFor(const std::string& accountName) const;
    std::optional<ConnectionId> connectionOfAccount(const std::string& accountName) const;
    bool hasSpectator(ConnectionId connection) const;
    const std::vector<ConnectionId>& spectators() const;
    bool bothSeatsTaken() const;
    bool isEmpty() const;

private:
    struct Seat {
        ConnectionId connection;
        std::string accountName;
        bool connected = true;
        TimePoint disconnectedAt;
    };

    std::optional<int> seatOf(ConnectionId connection) const;
    std::optional<int> seatOfAccount(const std::string& accountName) const;
    bool bothPlayersConnected() const;
    std::vector<Outgoing> stateForEveryone() const;
    std::vector<Outgoing> joinedAndState(ConnectionId sender, int seatNumber) const;
    std::optional<Outgoing> rejectRequest(ConnectionId sender) const;
    std::vector<Outgoing> declineRequest(ConnectionId sender, std::array<bool, 2>& requested);
    std::vector<Outgoing> startNewGame(bool swapSeats);
    bool isGameOver() const;
    void resetGame();

    std::string roomId_;
    std::array<std::optional<Seat>, 2> seats_;
    std::vector<ConnectionId> spectators_;
    TicTacToe game_;
    std::array<bool, 2> rematchRequested_ = {false, false};
    std::array<bool, 2> swapRequested_ = {false, false};
};