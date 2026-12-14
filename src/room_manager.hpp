#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "room.hpp"

inline constexpr std::size_t kMaxRooms = 1000;
class RoomManager {
public:
    std::vector<Outgoing> handleMessage(ConnectionId sender, const std::string& text);
    std::vector<Outgoing> handleDisconnect(ConnectionId connection, TimePoint now = Clock::now());
    std::vector<Outgoing> sweepExpiredSeats(TimePoint now = Clock::now());
    bool logIn(ConnectionId connection, const std::string& accountName);
    bool isLoggedIn(ConnectionId connection) const;

private:
    std::vector<Outgoing> handleCreateRoom(ConnectionId sender);    std::vector<Outgoing> handleJoinRoom(ConnectionId sender, const JoinRoomRequest& request);
    std::vector<Outgoing> handleRejoinRoom(ConnectionId sender, const RejoinRoomRequest& request);
    std::vector<Outgoing> handleMove(ConnectionId sender, const MoveRequest& request);
    std::string generateRoomId() const;

    std::unordered_map<std::string, Room> rooms_;
    std::unordered_map<ConnectionId, std::string> roomIdByConnection_;
    std::unordered_map<ConnectionId, std::string> accountNameByConnection_;
};