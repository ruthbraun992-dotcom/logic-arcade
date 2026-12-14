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

std::vector<Outgoing> RoomManager::handleCreateRoom(ConnectionId sender) {
    auto account = accountNameByConnection_.find(sender);
    if (account == accountNameByConnection_.end()) return {errorTo(sender, "log in first")};
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};
    if (rooms_.size() >= kMaxRooms) return {errorTo(sender, "all rooms are full, please try again later")};

    std::string roomId = generateRoomId();
    roomIdByConnection_[sender] = roomId;

    std::vector<Outgoing> outgoing;
    outgoing.push_back({sender, makeRoomCreatedMessage(roomId)});
    std::vector<Outgoing> joinMessages = rooms_[roomId].handleJoin(sender, JoinRequest{account->second});
    outgoing.insert(outgoing.end(), joinMessages.begin(), joinMessages.end());
    return outgoing;
}

std::vector<Outgoing> RoomManager::handleJoinRoom(ConnectionId sender, const JoinRoomRequest& request) {
    auto account = accountNameByConnection_.find(sender);
    if (account == accountNameByConnection_.end()) return {errorTo(sender, "log in first")};
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};
    auto found = rooms_.find(request.roomId);
    if (found == rooms_.end()) return {errorTo(sender, "room not found")};

    Room& room = found->second;
    if (room.bothSeatsTaken()) return {errorTo(sender, "room is full")};

    roomIdByConnection_[sender] = request.roomId;
    return room.handleJoin(sender, JoinRequest{account->second});
}

std::vector<Outgoing> RoomManager::handleMove(ConnectionId sender, const MoveRequest& request) {
    auto found = roomIdByConnection_.find(sender);
    if (found == roomIdByConnection_.end()) return {errorTo(sender, "join a room before moving")};
    return rooms_.at(found->second).handleMove(sender, request);
}

std::vector<Outgoing> RoomManager::handleMessage(ConnectionId sender, const std::string& text) {
    std::optional<ClientMessage> message = parseClientMessage(text);
    if (!message) return {errorTo(sender, "invalid message")};
    if (message->createRoom) return handleCreateRoom(sender);    if (message->joinRoom) return handleJoinRoom(sender, *message->joinRoom);
    if (message->rejoinRoom) return handleRejoinRoom(sender, *message->rejoinRoom);
    if (message->move) return handleMove(sender, *message->move);
    return {errorTo(sender, "create or join a room first")};
}

std::vector<Outgoing> RoomManager::handleDisconnect(ConnectionId connection, TimePoint now) {
    accountNameByConnection_.erase(connection);    auto found = roomIdByConnection_.find(connection);
    if (found == roomIdByConnection_.end()) return {};
    std::vector<Outgoing> outgoing = rooms_.at(found->second).handleDisconnect(connection, now);
    roomIdByConnection_.erase(found);
    return outgoing;
}

std::vector<Outgoing> RoomManager::handleRejoinRoom(ConnectionId sender, const RejoinRoomRequest& request) {
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};

    auto found = rooms_.find(request.roomId);
    if (found == rooms_.end()) return {errorTo(sender, "room not found")};

    Room& room = found->second;
    std::vector<Outgoing> outgoing = room.handleRejoin(sender, request.token);
    if (room.isSeated(sender)) roomIdByConnection_[sender] = request.roomId;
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