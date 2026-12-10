#include "room.hpp"

namespace {
Outgoing errorTo(ConnectionId target, const std::string& reason) {
    return {target, makeErrorMessage(reason)};
}
}

std::optional<int> Room::seatOf(ConnectionId connection) const {
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (seats_[seatNumber] && seats_[seatNumber]->connection == connection) {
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

std::vector<Outgoing> Room::stateForAllPlayers() const {
    std::array<int, 9> board;
    for (int cellIndex = 0; cellIndex < 9; ++cellIndex) {
        board[cellIndex] = game_.cellOwner(cellIndex);
    }

    std::array<std::string, 2> playerNames;
    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (seats_[seatNumber]) playerNames[seatNumber] = seats_[seatNumber]->displayName;
    }

    const std::string stateText =
        makeStateMessage(board, game_.currentPlayer(), game_.result(), playerNames);

    std::vector<Outgoing> outgoing;
    for (const auto& seat : seats_) {
        if (seat) outgoing.push_back({seat->connection, stateText});
    }
    return outgoing;
}

std::vector<Outgoing> Room::handleJoin(ConnectionId sender, const JoinRequest& request) {
    if (seatOf(sender)) return {errorTo(sender, "already joined")};

    for (int seatNumber = 0; seatNumber < 2; ++seatNumber) {
        if (!seats_[seatNumber]) {
            seats_[seatNumber] = Seat{sender, request.displayName};
            std::vector<Outgoing> outgoing;
            outgoing.push_back({sender, makeJoinedMessage(seatNumber)});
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
    if (!bothSeatsTaken()) return {errorTo(sender, "waiting for an opponent")};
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

std::vector<Outgoing> Room::handleDisconnect(ConnectionId connection) {
    std::optional<int> seatNumber = seatOf(connection);
    if (!seatNumber) return {};
    seats_[*seatNumber].reset();
    game_ = TicTacToe();
    return stateForAllPlayers();
}