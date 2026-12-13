#include "room.hpp"
#include <random>

namespace {
Outgoing errorTo(ConnectionId target, const std::string& reason) {
    return {target, makeErrorMessage(reason)};
}
const std::string kTokenAlphabet = "abcdefghjkmnpqrstuvwxyz23456789";
const size_t kTokenLength = 24;

std::string generateToken() {
    std::random_device randomSource;
    std::uniform_int_distribution<size_t> pickCharacter(0, kTokenAlphabet.size() - 1);
    std::string token;
    for (size_t position = 0; position < kTokenLength; ++position) {
        token += kTokenAlphabet[pickCharacter(randomSource)];
    }
    return token;
}
}

std::optional<int> Room::seatOf(ConnectionId connection) const {
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (seats_[seatNumber] && seats_[seatNumber]->connected &&
            seats_[seatNumber]->connection == connection) {
                    return seatNumber;
        }
    }
    return std::nullopt;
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

bool Room::isSeated(ConnectionId connection) const {
    return seatOf(connection).has_value();
}

std::vector<Outgoing> Room::stateForAllPlayers() const {
    std::array<int, 9> board;
    for (int cellIndex = 0; cellIndex < 9; ++cellIndex) {
        board[cellIndex] = game_.cellOwner(cellIndex);
    }

       std::array<std::string, 2> playerNames;
    std::array<bool, 2> playersConnected = {false, false};
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (seats_[seatNumber]) {
            playerNames[seatNumber] = seats_[seatNumber]->displayName;
            playersConnected[seatNumber] = seats_[seatNumber]->connected;
        }
    }

    const std::string stateText = makeStateMessage(
        board, game_.currentPlayer(), game_.result(), playerNames, playersConnected);

    std::vector<Outgoing> outgoing;
    for (const auto& seat : seats_) {
        if (seat && seat->connected) outgoing.push_back({seat->connection, stateText});
    }
    return outgoing;
}

std::vector<Outgoing> Room::handleJoin(ConnectionId sender, const JoinRequest& request) {
    if (seatOf(sender)) return {errorTo(sender, "already joined")};

    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (!seats_[seatNumber]) {
            const std::string token = generateToken();
            seats_[seatNumber] = Seat{sender, request.displayName, token};
            std::vector<Outgoing> outgoing;
            outgoing.push_back({sender, makeJoinedMessage(seatNumber, token)});
            std::vector<Outgoing> stateMessages = stateForAllPlayers();
            outgoing.insert(outgoing.end(), stateMessages.begin(), stateMessages.end());
            return outgoing;
        }
    }
    return {errorTo(sender, "room is full")};
}

std::vector<Outgoing> Room::handleMove(ConnectionId sender, const MoveRequest& request) {
    std::optional<int> seatNumber = seatOf(sender);
    if (!seatNumber) return {errorTo(sender, "join before moving")};
    if (!bothPlayersConnected()) return {errorTo(sender, "waiting for an opponent")};
    if (!game_.apply(*seatNumber, request.move)) return {errorTo(sender, "illegal move")};
    return stateForAllPlayers();
}

std::vector<Outgoing> Room::handleMessage(ConnectionId sender, const std::string& text) {
    std::optional<ClientMessage> message = parseClientMessage(text);
    if (!message) return {errorTo(sender, "invalid message")};
    if (message->join) return handleJoin(sender, *message->join);
    if (message->move) return handleMove(sender, *message->move);
    return {errorTo(sender, "invalid message")};
}
std::vector<Outgoing> Room::handleDisconnect(ConnectionId connection, TimePoint now) {
    std::optional<int> seatNumber = seatOf(connection);
    if (!seatNumber) return {};
    seats_[*seatNumber]->connected = false;
    seats_[*seatNumber]->disconnectedAt = now;
    return stateForAllPlayers();
}

std::vector<Outgoing> Room::handleRejoin(ConnectionId sender, const std::string& token) {
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        std::optional<Seat>& seat = seats_[seatNumber];
        if (!seat || seat->token != token) continue;
        if (seat->connected) return {errorTo(sender, "seat is still connected")};
        seat->connection = sender;
        seat->connected = true;
        std::vector<Outgoing> outgoing;
        outgoing.push_back({sender, makeJoinedMessage(seatNumber, token)});
        std::vector<Outgoing> stateMessages = stateForAllPlayers();
        outgoing.insert(outgoing.end(), stateMessages.begin(), stateMessages.end());
        return outgoing;
    }
    return {errorTo(sender, "seat not found")};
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
    game_ = TicTacToe();
    return stateForAllPlayers();
}