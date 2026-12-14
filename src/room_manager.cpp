#include "room_manager.hpp"
#include <random>

namespace {
const std::string kRoomIdAlphabet = "abcdefghjkmnpqrstuvwxyz23456789";
const size_t kRoomIdLength = 10;

Outgoing errorTo(ConnectionId target, const std::string& reason) {
    return {target, makeErrorMessage(reason)};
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

std::vector<Outgoing> RoomManager::returnToSeat(ConnectionId sender, const std::string& accountName,
                                                const std::string& roomId) {
    Room& room = rooms_.at(roomId);
    if (room.connectionOfAccount(accountName)) return {{sender, makeSeatElsewhereMessage(roomId)}};
    roomIdByConnection_[sender] = roomId;
    return room.reconnectAccount(sender, accountName);
}

std::vector<Outgoing> RoomManager::handleCreateRoom(ConnectionId sender) {
    auto account = accountNameByConnection_.find(sender);
    if (account == accountNameByConnection_.end()) return {errorTo(sender, "log in first")};
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};
    if (findRoomOfAccount(account->second)) return {errorTo(sender, "already playing in another room")};
    if (rooms_.size() >= kMaxRooms) return {errorTo(sender, "all rooms are full, please try again later")};

    std::string roomId = generateRoomId();
    Room& room = rooms_.emplace(roomId, Room(roomId)).first->second;
    roomIdByConnection_[sender] = roomId;

    std::vector<Outgoing> outgoing;
    outgoing.push_back({sender, makeRoomCreatedMessage(roomId)});
    std::vector<Outgoing> joinMessages = room.handleJoin(sender, JoinRequest{account->second});
    outgoing.insert(outgoing.end(), joinMessages.begin(), joinMessages.end());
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
    if (room.bothSeatsTaken()) return {errorTo(sender, "room is full")};

    roomIdByConnection_[sender] = request.roomId;
    return room.handleJoin(sender, JoinRequest{account->second});
}

std::vector<Outgoing> RoomManager::handleTakeOverSeat(ConnectionId sender) {
    auto account = accountNameByConnection_.find(sender);
    if (account == accountNameByConnection_.end()) return {errorTo(sender, "log in first")};
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};

    std::optional<std::string> roomId = findRoomOfAccount(account->second);
    if (!roomId) return {errorTo(sender, "seat not found")};

    Room& room = rooms_.at(*roomId);
    std::vector<Outgoing> outgoing;
    std::optional<ConnectionId> previousConnection = room.connectionOfAccount(account->second);
    if (previousConnection) {
        roomIdByConnection_.erase(*previousConnection);
        outgoing.push_back({*previousConnection, makeMovedElsewhereMessage()});
    }
    roomIdByConnection_[sender] = *roomId;
    std::vector<Outgoing> joinMessages = room.reconnectAccount(sender, account->second);
    outgoing.insert(outgoing.end(), joinMessages.begin(), joinMessages.end());
    return outgoing;
}

std::vector<Outgoing> RoomManager::resumeSeat(ConnectionId connection) {
    auto account = accountNameByConnection_.find(connection);
    if (account == accountNameByConnection_.end()) return {};
    if (roomIdByConnection_.count(connection) > 0) return {};
    std::optional<std::string> roomId = findRoomOfAccount(account->second);
    if (!roomId) return {};
    return returnToSeat(connection, account->second, *roomId);
}

std::vector<Outgoing> RoomManager::handleMove(ConnectionId sender, const MoveRequest& request) {
    auto found = roomIdByConnection_.find(sender);
    if (found == roomIdByConnection_.end()) return {errorTo(sender, "join a room before moving")};
    return rooms_.at(found->second).handleMove(sender, request);
}

std::vector<Outgoing> RoomManager::handleMessage(ConnectionId sender, const std::string& text) {
    std::optional<ClientMessage> message = parseClientMessage(text);
    if (!message) return {errorTo(sender, "invalid message")};
    if (message->createRoom) return handleCreateRoom(sender);
    if (message->joinRoom) return handleJoinRoom(sender, *message->joinRoom);
    if (message->takeOverSeat) return handleTakeOverSeat(sender);
    if (message->move) return handleMove(sender, *message->move);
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
        std::vector<Outgoing> roomMessages = roomEntry->second.releaseExpiredSeats(now);
        outgoing.insert(outgoing.end(), roomMessages.begin(), roomMessages.end());
        if (roomEntry->second.isEmpty()) {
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