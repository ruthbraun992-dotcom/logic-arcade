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

std::vector<Outgoing> RoomManager::handleCreateRoom(ConnectionId sender, const JoinRequest& request) {
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};
    if (rooms_.size() >= kMaxRooms) return {errorTo(sender, "all rooms are full, please try again later")};

    std::string roomId = generateRoomId();
    roomIdByConnection_[sender] = roomId;

    std::vector<Outgoing> outgoing;
    outgoing.push_back({sender, makeRoomCreatedMessage(roomId)});
    std::vector<Outgoing> joinMessages = rooms_[roomId].handleJoin(sender, request);
    outgoing.insert(outgoing.end(), joinMessages.begin(), joinMessages.end());
    return outgoing;
}

std::vector<Outgoing> RoomManager::handleJoinRoom(ConnectionId sender, const JoinRoomRequest& request) {
    if (roomIdByConnection_.count(sender) > 0) return {errorTo(sender, "already in a room")};

    auto found = rooms_.find(request.roomId);
    if (found == rooms_.end()) return {errorTo(sender, "room not found")};

    Room& room = found->second;
    if (room.bothSeatsTaken()) return {errorTo(sender, "room is full")};

    roomIdByConnection_[sender] = request.roomId;
    return room.handleJoin(sender, JoinRequest{request.displayName});
}

std::vector<Outgoing> RoomManager::handleMove(ConnectionId sender, const MoveRequest& request) {
    auto found = roomIdByConnection_.find(sender);
    if (found == roomIdByConnection_.end()) return {errorTo(sender, "join a room before moving")};
    return rooms_.at(found->second).handleMove(sender, request);
}

std::vector<Outgoing> RoomManager::handleMessage(ConnectionId sender, const std::string& text) {
    std::optional<ClientMessage> message = parseClientMessage(text);
    if (!message) return {errorTo(sender, "invalid message")};
    if (message->createRoom) return handleCreateRoom(sender, *message->createRoom);
    if (message->joinRoom) return handleJoinRoom(sender, *message->joinRoom);
    if (message->move) return handleMove(sender, *message->move);
    return {errorTo(sender, "create or join a room first")};
}

std::vector<Outgoing> RoomManager::handleDisconnect(ConnectionId connection) {
    auto found = roomIdByConnection_.find(connection);
    if (found == roomIdByConnection_.end()) return {};
    const std::string roomId = found->second;
    Room& room = rooms_.at(roomId);
    std::vector<Outgoing> outgoing = room.handleDisconnect(connection);
    if (room.isEmpty()) rooms_.erase(roomId);
    roomIdByConnection_.erase(found);
    return outgoing;
}