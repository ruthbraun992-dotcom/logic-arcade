#include "room.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>
#include "game_catalog.hpp"

namespace {
const int kSpectatorViewer = -1;
const ConnectionId kNoConnection = -1;

std::string computerName(ComputerLevel level) {
    if (level == ComputerLevel::Easy) return "Computer (Easy)";
    if (level == ComputerLevel::Medium) return "Computer (Medium)";
    return "Computer (Hard)";
}

Outgoing errorTo(ConnectionId target, const std::string& reason) {
    return {target, makeErrorMessage(reason)};
}

bool all(const std::vector<bool>& flags) {
    return std::all_of(flags.begin(), flags.end(), [](bool flag) { return flag; });
}

bool any(const std::vector<bool>& flags) {
    return std::any_of(flags.begin(), flags.end(), [](bool flag) { return flag; });
}
}

Room::Room(std::string roomId, std::string gameName, std::optional<ComputerLevel> computerLevel)
    : roomId_(std::move(roomId)),
      gameName_(std::move(gameName)),
      game_(createGame(gameName_)),
      computerLevel_(computerLevel) {
    if (!game_) throw std::invalid_argument("unknown game: " + gameName_);
    const std::size_t seatCount = static_cast<std::size_t>(game_->playerCount());
    seats_.resize(seatCount);
    rematchRequested_.assign(seatCount, false);
    swapRequested_.assign(seatCount, false);
    if (computerLevel_) {
        if (!game_->supportsComputer() || seatCount < 2) {
            throw std::invalid_argument("no computer opponent for: " + gameName_);
        }
        seats_.back() = Seat{kNoConnection, computerName(*computerLevel_), true, TimePoint{}, true};
    }
}

std::optional<int> Room::seatOf(ConnectionId connection) const {
    for (std::size_t seatNumber = 0; seatNumber < seats_.size(); ++seatNumber) {
        const auto& seat = seats_[seatNumber];
        if (seat && !seat->isComputer && seat->connected && seat->connection == connection) {
            return static_cast<int>(seatNumber);
        }
    }
    return std::nullopt;
}

std::optional<int> Room::seatOfAccount(const std::string& accountName) const {
    for (std::size_t seatNumber = 0; seatNumber < seats_.size(); ++seatNumber) {
        const auto& seat = seats_[seatNumber];
        if (seat && !seat->isComputer && seat->accountName == accountName) {
            return static_cast<int>(seatNumber);
        }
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

const std::string& Room::gameName() const {
    return gameName_;
}

bool Room::allSeatsTaken() const {
    return std::all_of(seats_.begin(), seats_.end(), [](const auto& seat) { return seat.has_value(); });
}

bool Room::isEmpty() const {
    return std::none_of(seats_.begin(), seats_.end(),
                        [](const auto& seat) { return seat.has_value() && !seat->isComputer; });
}

bool Room::allPlayersConnected() const {
    return std::all_of(seats_.begin(), seats_.end(),
                       [](const auto& seat) { return seat.has_value() && seat->connected; });
}

RoomStateView Room::stateView() const {
    RoomStateView view;
    view.gameName = gameName_;
    view.playerToMove = game_->currentPlayer();
    view.result = game_->result();
    view.playerNames.assign(seats_.size(), "");
    view.playersConnected.assign(seats_.size(), false);
    view.playersAreComputer.assign(seats_.size(), false);
    for (std::size_t seatNumber = 0; seatNumber < seats_.size(); ++seatNumber) {
        if (seats_[seatNumber]) {
            view.playerNames[seatNumber] = seats_[seatNumber]->accountName;
            view.playersConnected[seatNumber] = seats_[seatNumber]->connected;
            view.playersAreComputer[seatNumber] = seats_[seatNumber]->isComputer;
        }
    }
    view.spectatorCount = static_cast<int>(spectators_.size());
    view.rematchRequested = rematchRequested_;
    view.swapRequested = swapRequested_;
    return view;
}

std::vector<Outgoing> Room::stateForEveryone() const {
    RoomStateView view = stateView();
    std::vector<Outgoing> outgoing;
    for (std::size_t seatNumber = 0; seatNumber < seats_.size(); ++seatNumber) {
        const auto& seat = seats_[seatNumber];
        if (!seat || seat->isComputer || !seat->connected) continue;
        view.gameView = game_->viewFor(static_cast<int>(seatNumber));
        outgoing.push_back({seat->connection, makeStateMessage(view)});
    }
    if (!spectators_.empty()) {
        view.gameView = game_->viewFor(kSpectatorViewer);
        const std::string spectatorText = makeStateMessage(view);
        for (ConnectionId spectator : spectators_) {
            outgoing.push_back({spectator, spectatorText});
        }
    }
    return outgoing;
}

std::vector<Outgoing> Room::joinedAndState(ConnectionId sender, int seatNumber) const {
    std::vector<Outgoing> outgoing;
    outgoing.push_back({sender, makeJoinedMessage(seatNumber, roomId_, gameName_)});
    std::vector<Outgoing> stateMessages = stateForEveryone();
    outgoing.insert(outgoing.end(), stateMessages.begin(), stateMessages.end());
    return outgoing;
}

std::vector<Outgoing> Room::handleJoin(ConnectionId sender, const JoinRequest& request) {
    if (seatOf(sender)) return {errorTo(sender, "already joined")};

    for (std::size_t seatNumber = 0; seatNumber < seats_.size(); ++seatNumber) {
        if (!seats_[seatNumber]) {
            seats_[seatNumber] = Seat{sender, request.displayName};
            return joinedAndState(sender, static_cast<int>(seatNumber));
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
    outgoing.push_back({sender, makeSpectatingMessage(roomId_, gameName_)});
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
    if (allSeatsTaken()) return {errorTo(sender, "room is full")};
    spectators_.erase(found);
    return handleJoin(sender, JoinRequest{accountName});
}

std::vector<Outgoing> Room::handleMove(ConnectionId sender, const MoveRequest& request) {
    std::optional<int> seatNumber = seatOf(sender);
    if (!seatNumber) {
        return {errorTo(sender, hasSpectator(sender) ? "spectators cannot move" : "join before moving")};
    }
    if (!allPlayersConnected()) return {errorTo(sender, "waiting for an opponent")};
    if (!game_->apply(*seatNumber, request.move)) return {errorTo(sender, "illegal move")};
    playComputerTurns();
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
    return game_->result().status != Status::InProgress;
}

void Room::resetGame() {
    game_ = createGame(gameName_);
    rematchRequested_.assign(seats_.size(), false);
    swapRequested_.assign(seats_.size(), false);
}

std::optional<Outgoing> Room::rejectRequest(ConnectionId sender) const {
    if (!seatOf(sender)) return errorTo(sender, "only players can do that");
    if (seats_.size() != 2) return errorTo(sender, "not available for this game");
    if (!allSeatsTaken()) return errorTo(sender, "waiting for an opponent");
    return std::nullopt;
}

std::vector<Outgoing> Room::startNewGame(bool swapSeats) {
    if (swapSeats) std::swap(seats_[0], seats_[1]);
    resetGame();
    playComputerTurns();
    std::vector<Outgoing> outgoing;
    for (std::size_t seatNumber = 0; seatNumber < seats_.size(); ++seatNumber) {
        const auto& seat = seats_[seatNumber];
        if (seat && !seat->isComputer && seat->connected) {
            outgoing.push_back(
                {seat->connection, makeJoinedMessage(static_cast<int>(seatNumber), roomId_, gameName_)});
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
    markComputerRequests(rematchRequested_);
    if (all(rematchRequested_)) return startNewGame(true);
    return stateForEveryone();
}

std::vector<Outgoing> Room::requestSwap(ConnectionId sender) {
    if (std::optional<Outgoing> rejection = rejectRequest(sender)) return {*rejection};
    swapRequested_[*seatOf(sender)] = true;
    markComputerRequests(swapRequested_);
    if (all(swapRequested_)) return startNewGame(!isGameOver());
    return stateForEveryone();
}

std::vector<Outgoing> Room::declineRequest(ConnectionId sender, std::vector<bool>& requested) {
    if (!seatOf(sender)) return {errorTo(sender, "only players can do that")};
    if (!any(requested)) return {};
    requested.assign(requested.size(), false);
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

void Room::playComputerTurns() {
    if (!computerLevel_) return;
    while (!isGameOver()) {
        const int playerToMove = game_->currentPlayer();
        const auto& seat = seats_[static_cast<std::size_t>(playerToMove)];
        if (!seat || !seat->isComputer) return;
        std::optional<Move> move = game_->computerMove(*computerLevel_, randomEngine_);
        if (!move || !game_->apply(playerToMove, *move)) return;
    }
}

void Room::markComputerRequests(std::vector<bool>& requested) const {
    for (std::size_t seatNumber = 0; seatNumber < seats_.size(); ++seatNumber) {
        if (seats_[seatNumber] && seats_[seatNumber]->isComputer) requested[seatNumber] = true;
    }
}