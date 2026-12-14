#include "room.hpp"
#include <algorithm>
#include <utility>

namespace {
Outgoing errorTo(ConnectionId target, const std::string& reason) {
    return {target, makeErrorMessage(reason)};
}
}

Room::Room(std::string roomId) : roomId_(std::move(roomId)) {}

std::optional<int> Room::seatOf(ConnectionId connection) const {
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (seats_[seatNumber] && seats_[seatNumber]->connected &&
            seats_[seatNumber]->connection == connection) {
            return seatNumber;
        }
    }
    return std::nullopt;
}

std::optional<int> Room::seatOfAccount(const std::string& accountName) const {
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (seats_[seatNumber] && seats_[seatNumber]->accountName == accountName) return seatNumber;
    }
    return std::nullopt;
}

bool Room::hasSeatFor(const std::string& accountName) const {
    return seatOfAccount(accountName).has_value();
}

std::optional<ConnectionId> Room::connectionOfAccount(const std::string& accountName) const {
    std::optional<int> seatNumber = seatOfAccount(accountName);
    if (!seatNumber || !seats_[*seatNumber]->connected) return std::nullopt;
    return seats_[*seatNumber]->connection;
}

bool Room::hasSpectator(ConnectionId connection) const {
    return std::find(spectators_.begin(), spectators_.end(), connection) != spectators_.end();
}

const std::vector<ConnectionId>& Room::spectators() const {
    return spectators_;
}

bool Room::bothSeatsTaken() const {
    return seats_[0].has_value() && seats_[1].has_value();
}

bool Room::isEmpty() const {
    return !seats_[0].has_value() && !seats_[1].has_value();
}

bool Room::bothPlayersConnected() const {
    return bothSeatsTaken() && seats_[0]->connected && seats_[1]->connected;
}

std::vector<Outgoing> Room::stateForEveryone() const {
    std::array<int, 9> board;
    for (int cellIndex = 0; cellIndex < 9; ++cellIndex) {
        board[cellIndex] = game_.cellOwner(cellIndex);
    }

    std::array<std::string, 2> playerNames;
    std::array<bool, 2> playersConnected = {false, false};
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (seats_[seatNumber]) {
            playerNames[seatNumber] = seats_[seatNumber]->accountName;
            playersConnected[seatNumber] = seats_[seatNumber]->connected;
        }
    }

    const std::string stateText = makeStateMessage(board, game_.currentPlayer(), game_.result(), playerNames,
                                                   playersConnected, static_cast<int>(spectators_.size()),
                                                   rematchRequested_, swapRequested_);

    std::vector<Outgoing> outgoing;
    for (const auto& seat : seats_) {
        if (seat && seat->connected) outgoing.push_back({seat->connection, stateText});
    }
    for (ConnectionId spectator : spectators_) {
        outgoing.push_back({spectator, stateText});
    }
    return outgoing;
}

std::vector<Outgoing> Room::joinedAndState(ConnectionId sender, int seatNumber) const {
    std::vector<Outgoing> outgoing;
    outgoing.push_back({sender, makeJoinedMessage(seatNumber, roomId_)});
    std::vector<Outgoing> stateMessages = stateForEveryone();
    outgoing.insert(outgoing.end(), stateMessages.begin(), stateMessages.end());
    return outgoing;
}

std::vector<Outgoing> Room::handleJoin(ConnectionId sender, const JoinRequest& request) {
    if (seatOf(sender)) return {errorTo(sender, "already joined")};

    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (!seats_[seatNumber]) {
            seats_[seatNumber] = Seat{sender, request.displayName};
            return joinedAndState(sender, seatNumber);
        }
    }
    return {errorTo(sender, "room is full")};
}

std::vector<Outgoing> Room::reconnectAccount(ConnectionId sender, const std::string& accountName) {
    std::optional<int> seatNumber = seatOfAccount(accountName);
    if (!seatNumber) return {errorTo(sender, "seat not found")};
    seats_[*seatNumber]->connection = sender;
    seats_[*seatNumber]->connected = true;
    return joinedAndState(sender, *seatNumber);
}

std::vector<Outgoing> Room::addSpectator(ConnectionId sender) {
    if (seatOf(sender) || hasSpectator(sender)) return {errorTo(sender, "already joined")};
    if (spectators_.size() >= kMaxSpectators) return {errorTo(sender, "too many spectators")};
    spectators_.push_back(sender);

    std::vector<Outgoing> outgoing;
    outgoing.push_back({sender, makeSpectatingMessage(roomId_)});
    std::vector<Outgoing> stateMessages = stateForEveryone();
    outgoing.insert(outgoing.end(), stateMessages.begin(), stateMessages.end());
    return outgoing;
}

std::vector<Outgoing> Room::removeSpectator(ConnectionId connection) {
    auto found = std::find(spectators_.begin(), spectators_.end(), connection);
    if (found == spectators_.end()) return {};
    spectators_.erase(found);
    return stateForEveryone();
}

std::vector<Outgoing> Room::seatSpectator(ConnectionId sender, const std::string& accountName) {
    if (seatOf(sender)) return {errorTo(sender, "already joined")};
    auto found = std::find(spectators_.begin(), spectators_.end(), sender);
    if (found == spectators_.end()) return {errorTo(sender, "watch the room first")};
    if (bothSeatsTaken()) return {errorTo(sender, "room is full")};
    spectators_.erase(found);
    return handleJoin(sender, JoinRequest{accountName});
}

std::vector<Outgoing> Room::handleMove(ConnectionId sender, const MoveRequest& request) {
    std::optional<int> seatNumber = seatOf(sender);
    if (!seatNumber) {
        return {errorTo(sender, hasSpectator(sender) ? "spectators cannot move" : "join before moving")};
    }
    if (!bothPlayersConnected()) return {errorTo(sender, "waiting for an opponent")};
    if (!game_.apply(*seatNumber, request.move)) return {errorTo(sender, "illegal move")};
    return stateForEveryone();
}

std::vector<Outgoing> Room::handleMessage(ConnectionId sender, const std::string& text) {
    std::optional<ClientMessage> message = parseClientMessage(text);
    if (!message) return {errorTo(sender, "invalid message")};
    if (message->join) return handleJoin(sender, *message->join);
    if (message->move) return handleMove(sender, *message->move);
    return {errorTo(sender, "invalid message")};
}

std::vector<Outgoing> Room::handleDisconnect(ConnectionId connection, TimePoint now) {
    if (hasSpectator(connection)) return removeSpectator(connection);
    std::optional<int> seatNumber = seatOf(connection);
    if (!seatNumber) return {};
    seats_[*seatNumber]->connected = false;
    seats_[*seatNumber]->disconnectedAt = now;
    return stateForEveryone();
}

std::vector<Outgoing> Room::releaseExpiredSeats(TimePoint now) {
    bool anySeatReleased = false;
    for (auto& seat : seats_) {
        if (seat && !seat->connected && now - seat->disconnectedAt >= kSeatHoldDuration) {
            seat.reset();
            anySeatReleased = true;
        }
    }
    if (!anySeatReleased) return {};
    resetGame();
    return stateForEveryone();
}

bool Room::isGameOver() const {
    return game_.result().status != Status::InProgress;
}

void Room::resetGame() {
    game_ = TicTacToe();
    rematchRequested_ = {false, false};
    swapRequested_ = {false, false};
}

std::optional<Outgoing> Room::rejectRequest(ConnectionId sender) const {
    if (!seatOf(sender)) return errorTo(sender, "only players can do that");
    if (!bothSeatsTaken()) return errorTo(sender, "waiting for an opponent");
    return std::nullopt;
}

std::vector<Outgoing> Room::startNewGame(bool swapSeats) {
    if (swapSeats) std::swap(seats_[0], seats_[1]);
    resetGame();
    std::vector<Outgoing> outgoing;
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (seats_[seatNumber] && seats_[seatNumber]->connected) {
            outgoing.push_back({seats_[seatNumber]->connection, makeJoinedMessage(seatNumber, roomId_)});
        }
    }
    std::vector<Outgoing> stateMessages = stateForEveryone();
    outgoing.insert(outgoing.end(), stateMessages.begin(), stateMessages.end());
    return outgoing;
}

std::vector<Outgoing> Room::requestRematch(ConnectionId sender) {
    if (std::optional<Outgoing> rejection = rejectRequest(sender)) return {*rejection};
    if (!isGameOver()) return {errorTo(sender, "game is not over")};
    rematchRequested_[*seatOf(sender)] = true;
    if (rematchRequested_[0] && rematchRequested_[1]) return startNewGame(true);
    return stateForEveryone();
}

std::vector<Outgoing> Room::requestSwap(ConnectionId sender) {
    if (std::optional<Outgoing> rejection = rejectRequest(sender)) return {*rejection};
    swapRequested_[*seatOf(sender)] = true;
    if (swapRequested_[0] && swapRequested_[1]) return startNewGame(!isGameOver());
    return stateForEveryone();
}

std::vector<Outgoing> Room::declineRequest(ConnectionId sender, std::array<bool, 2>& requested) {
    if (!seatOf(sender)) return {errorTo(sender, "only players can do that")};
    if (!requested[0] && !requested[1]) return {};
    requested = {false, false};
    return stateForEveryone();
}

std::vector<Outgoing> Room::declineRematch(ConnectionId sender) {
    return declineRequest(sender, rematchRequested_);
}

std::vector<Outgoing> Room::declineSwap(ConnectionId sender) {
    return declineRequest(sender, swapRequested_);
}

std::vector<Outgoing> Room::leaveSeat(ConnectionId connection) {
    std::optional<int> seatNumber = seatOf(connection);
    if (!seatNumber) return {};
    seats_[*seatNumber].reset();
    resetGame();
    return stateForEveryone();
}