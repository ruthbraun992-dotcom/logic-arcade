#pragma once
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>
#include "game.hpp"
#include "protocol.hpp"

using ConnectionId = int;

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
inline constexpr std::chrono::minutes kSeatHoldDuration{10};
inline constexpr std::size_t kMaxSpectators = 10;
inline constexpr const char* kDefaultGameName = "tictactoe";

struct Outgoing {
    ConnectionId target;
    std::string text;
};

class Room {
public:
    explicit Room(std::string roomId = "", std::string gameName = kDefaultGameName,
                  std::optional<ComputerLevel> computerLevel = std::nullopt);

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
    const std::string& gameName() const;
    bool allSeatsTaken() const;
    bool isEmpty() const;

private:
    struct Seat {
        ConnectionId connection;
        std::string accountName;
        bool connected = true;
        TimePoint disconnectedAt{};
        bool isComputer = false;
    };

    std::optional<int> seatOf(ConnectionId connection) const;
    std::optional<int> seatOfAccount(const std::string& accountName) const;
    bool allPlayersConnected() const;
    RoomStateView stateView() const;
    std::vector<Outgoing> stateForEveryone() const;
    std::vector<Outgoing> joinedAndState(ConnectionId sender, int seatNumber) const;
    std::optional<Outgoing> rejectRequest(ConnectionId sender) const;
    std::vector<Outgoing> declineRequest(ConnectionId sender, std::vector<bool>& requested);
    std::vector<Outgoing> startNewGame(bool swapSeats);
    bool isGameOver() const;
    void resetGame();
    void playComputerTurns();
    void markComputerRequests(std::vector<bool>& requested) const;

    std::string roomId_;
    std::string gameName_;
    std::unique_ptr<Game> game_;
    std::vector<std::optional<Seat>> seats_;
    std::vector<ConnectionId> spectators_;
    std::vector<bool> rematchRequested_;
    std::vector<bool> swapRequested_;
    std::optional<ComputerLevel> computerLevel_;
    std::mt19937 randomEngine_{std::random_device{}()};
};