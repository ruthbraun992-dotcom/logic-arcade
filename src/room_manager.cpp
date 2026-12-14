#include "room_manager.hpp"
#include <random>
#include "game_catalog.hpp"

namespace {
const std::string kRoomIdAlphabet = "abcdefghjkmnpqrstuvwxyz23456789";
const size_t kRoomIdLength = 10;

Outgoing errorTo(ConnectionId target, const std::string& reason) {
    return {target, makeErrorMessage(reason)};
}

void append(std::vector<Outgoing>& outgoing, const std::vector<Outgoing>& more) {
    outgoing.insert(outgoing.end(), more.begin(), more.end());
}
}

std::string RoomManager::generateRoomId() const {
    std::random_device randomSource;
    std::uniform_int_distribution<size_t> pickCharacter(0, kRoomIdAlphabet.size() - 1);
    std::string roomId;
    do {
        roomId.clear();
        for (size_t position = 0; position < kRoomIdLength; ++position) {
            roomId += kRoomIdAlphabet[pickCharacter(randomSource)];
        }
    } while (rooms_.count(roomId) > 0);
    return roomId;
}

std::optional<std::string> RoomManager::findRoomOfAccount(const std::string& accountName) const {
    for (const auto& roomEntry : rooms_) {
        if (roomEntry.second.hasSeatFor(accountName)) return roomEntry.first;
    }
    return std::nullopt;
}

bool RoomManager::isSpectating(ConnectionId connection) const {
    auto found = roomIdByConnection_.find(connection);
    return found != roomIdByConnection_.end() && rooms_.at(found->second).hasSpectator(connection);
}

std::vector<Outgoing> RoomManager::watchRoom(ConnectionId sender, const std::string& roomId) {
    Room& room = rooms_.at(roomId);
    std::vector<Outgoing> outgoing = room.addSpectator(sender);
    if (room.hasSpectator(sender)) roomIdByConnection_[sender] = roomId;
    return outgoing;
}

std::vector<Outgoing> RoomManager::leaveSpectating(ConnectionId connection) {
    if (!isSpectating(connection)) return {};
    auto found = roomIdByConnection_.find(connection);
    std::vector<Outgoing> outgoing = rooms_.at(found->second).removeSpectator(connection);
    roomIdByConnection_.erase(found);
    return outgoing;
}

std::vector<Outgoing> RoomManager::returnToSeat(ConnectionId sender, const std::string& accountName,
                                                const std::string& roomId) {
    Room& room = rooms_.at(roomId);
    if (room.connectionOfAccount(accountName)) return {{sender, makeSeatElsewhereMessage(roomId)}};
    roomIdByConnection_[sender] = roomId;
    return room.reconnectAccount(sender, accountName);
}

std::vector<Outgoing> RoomManager::handleCreateRoom(ConnectionId sender, const CreateRoomRequest& request) {
    auto account = accountNameByConnection_.find(sender);
    if (account == accountNameByConnection_.end()) return {errorTo(sender, "log in first")};
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};
    if (findRoomOfAccount(account->second)) return {errorTo(sender, "already playing in another room")};
    if (!isKnownGame(request.gameName)) return {errorTo(sender, "unknown game")};
    if (request.computerLevel && !createGame(request.gameName)->supportsComputer()) {
        return {errorTo(sender, "computer not available for this game")};
    }
    if (rooms_.size() >= kMaxRooms) return {errorTo(sender, "all rooms are full, please try again later")};

    std::string roomId = generateRoomId();
    Room& room = rooms_.emplace(roomId, Room(roomId, request.gameName, request.computerLevel)).first->second;
    roomIdByConnection_[sender] = roomId;

    std::vector<Outgoing> outgoing;
    outgoing.push_back({sender, makeRoomCreatedMessage(roomId)});
    append(outgoing, room.handleJoin(sender, JoinRequest{account->second}));
    return outgoing;
}

std::vector<Outgoing> RoomManager::handleJoinRoom(ConnectionId sender, const JoinRoomRequest& request) {
    auto account = accountNameByConnection_.find(sender);
    if (account == accountNameByConnection_.end()) return {errorTo(sender, "log in first")};
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};

    std::optional<std::string> seatedRoomId = findRoomOfAccount(account->second);
    if (seatedRoomId && *seatedRoomId != request.roomId) {
        return {errorTo(sender, "already playing in another room")};
    }
    if (seatedRoomId) return returnToSeat(sender, account->second, *seatedRoomId);

    auto found = rooms_.find(request.roomId);
    if (found == rooms_.end()) return {errorTo(sender, "room not found")};

    Room& room = found->second;
    if (room.allSeatsTaken()) return watchRoom(sender, request.roomId);

    roomIdByConnection_[sender] = request.roomId;
    return room.handleJoin(sender, JoinRequest{account->second});
}

std::vector<Outgoing> RoomManager::handleWatchRoom(ConnectionId sender, const WatchRoomRequest& request) {
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};
    if (rooms_.count(request.roomId) == 0) return {errorTo(sender, "room not found")};
    return watchRoom(sender, request.roomId);
}

std::vector<Outgoing> RoomManager::handlePlay(ConnectionId sender) {
    auto account = accountNameByConnection_.find(sender);
    if (account == accountNameByConnection_.end()) return {errorTo(sender, "log in first")};
    auto current = roomIdByConnection_.find(sender);
    if (current == roomIdByConnection_.end()) return {errorTo(sender, "watch the room first")};

    std::optional<std::string> seatedRoomId = findRoomOfAccount(account->second);
    if (seatedRoomId) {
        const bool sameRoom = *seatedRoomId == current->second;
        return {errorTo(sender, sameRoom ? "already playing in this room" : "already playing in another room")};
    }
    return rooms_.at(current->second).seatSpectator(sender, account->second);
}

std::vector<Outgoing> RoomManager::handleTakeOverSeat(ConnectionId sender) {
    auto account = accountNameByConnection_.find(sender);
    if (account == accountNameByConnection_.end()) return {errorTo(sender, "log in first")};
    if (roomIdByConnection_.count(sender) > 0 && !isSpectating(sender)) {
        return {errorTo(sender, "already in a room")};
    }

    std::optional<std::string> roomId = findRoomOfAccount(account->second);
    if (!roomId) return {errorTo(sender, "seat not found")};

    std::vector<Outgoing> outgoing = leaveSpectating(sender);
    Room& room = rooms_.at(*roomId);
    std::optional<ConnectionId> previousConnection = room.connectionOfAccount(account->second);
    if (previousConnection) {
        roomIdByConnection_.erase(*previousConnection);
        outgoing.push_back({*previousConnection, makeMovedElsewhereMessage()});
    }
    roomIdByConnection_[sender] = *roomId;
    append(outgoing, room.reconnectAccount(sender, account->second));
    return outgoing;
}

std::vector<Outgoing> RoomManager::resumeSeat(ConnectionId connection) {
    auto account = accountNameByConnection_.find(connection);
    if (account == accountNameByConnection_.end()) return {};
    const bool spectating = isSpectating(connection);
    if (roomIdByConnection_.count(connection) > 0 && !spectating) return {};

    std::optional<std::string> seatedRoomId = findRoomOfAccount(account->second);
    if (seatedRoomId) {
        if (rooms_.at(*seatedRoomId).connectionOfAccount(account->second)) {
            return {{connection, makeSeatElsewhereMessage(*seatedRoomId)}};
        }
        std::vector<Outgoing> outgoing = leaveSpectating(connection);
        append(outgoing, returnToSeat(connection, account->second, *seatedRoomId));
        return outgoing;
    }

    if (!spectating) return {};
    Room& watchedRoom = rooms_.at(roomIdByConnection_.at(connection));
    if (watchedRoom.allSeatsTaken()) return {};
    return watchedRoom.seatSpectator(connection, account->second);
}

std::vector<Outgoing> RoomManager::handleMove(ConnectionId sender, const MoveRequest& request) {
    auto found = roomIdByConnection_.find(sender);
    if (found == roomIdByConnection_.end()) return {errorTo(sender, "join a room before moving")};
    return rooms_.at(found->second).handleMove(sender, request);
}

std::vector<Outgoing> RoomManager::handleRoomRequest(ConnectionId sender,
                                                     std::vector<Outgoing> (Room::*request)(ConnectionId)) {
    auto found = roomIdByConnection_.find(sender);
    if (found == roomIdByConnection_.end()) return {errorTo(sender, "create or join a room first")};
    Room& room = rooms_.at(found->second);
    return (room.*request)(sender);
}

void RoomManager::closeRoomForSpectators(const Room& room, std::vector<Outgoing>& outgoing) {
    for (ConnectionId spectator : room.spectators()) {
        outgoing.push_back({spectator, makeRoomClosedMessage()});
        roomIdByConnection_.erase(spectator);
    }
}

std::vector<Outgoing> RoomManager::handleLeaveRoom(ConnectionId sender) {
    auto found = roomIdByConnection_.find(sender);
    if (found == roomIdByConnection_.end()) return {errorTo(sender, "create or join a room first")};
    if (isSpectating(sender)) {
        std::vector<Outgoing> outgoing{{sender, makeLeftRoomMessage()}};
        append(outgoing, leaveSpectating(sender));
        return outgoing;
    }

    const std::string roomId = found->second;
    roomIdByConnection_.erase(found);
    Room& room = rooms_.at(roomId);
    std::vector<Outgoing> outgoing{{sender, makeLeftRoomMessage()}};
    append(outgoing, room.leaveSeat(sender));
    if (room.isEmpty()) {
        closeRoomForSpectators(room, outgoing);
        rooms_.erase(roomId);
    }
    return outgoing;
}

std::vector<Outgoing> RoomManager::handleMessage(ConnectionId sender, const std::string& text) {
    std::optional<ClientMessage> message = parseClientMessage(text);
    if (!message) return {errorTo(sender, "invalid message")};
    if (message->createRoom) return handleCreateRoom(sender, *message->createRoom);
    if (message->joinRoom) return handleJoinRoom(sender, *message->joinRoom);
    if (message->watchRoom) return handleWatchRoom(sender, *message->watchRoom);
    if (message->play) return handlePlay(sender);
    if (message->takeOverSeat) return handleTakeOverSeat(sender);
    if (message->move) return handleMove(sender, *message->move);
    if (message->rematch) return handleRoomRequest(sender, &Room::requestRematch);
    if (message->swap) return handleRoomRequest(sender, &Room::requestSwap);
    if (message->declineRematch) return handleRoomRequest(sender, &Room::declineRematch);
    if (message->declineSwap) return handleRoomRequest(sender, &Room::declineSwap);
    if (message->leaveRoom) return handleLeaveRoom(sender);
    return {errorTo(sender, "create or join a room first")};
}

std::vector<Outgoing> RoomManager::handleDisconnect(ConnectionId connection, TimePoint now) {
    accountNameByConnection_.erase(connection);
    auto found = roomIdByConnection_.find(connection);
    if (found == roomIdByConnection_.end()) return {};
    std::vector<Outgoing> outgoing = rooms_.at(found->second).handleDisconnect(connection, now);
    roomIdByConnection_.erase(found);
    return outgoing;
}

std::vector<Outgoing> RoomManager::sweepExpiredSeats(TimePoint now) {
    std::vector<Outgoing> outgoing;
    for (auto roomEntry = rooms_.begin(); roomEntry != rooms_.end();) {
        append(outgoing, roomEntry->second.releaseExpiredSeats(now));
        if (roomEntry->second.isEmpty()) {
            closeRoomForSpectators(roomEntry->second, outgoing);
            roomEntry = rooms_.erase(roomEntry);
        } else {
            ++roomEntry;
        }
    }
    return outgoing;
}

bool RoomManager::logIn(ConnectionId connection, const std::string& accountName) {
    return accountNameByConnection_.emplace(connection, accountName).second;
}

bool RoomManager::isLoggedIn(ConnectionId connection) const {
    return accountNameByConnection_.count(connection) > 0;
}