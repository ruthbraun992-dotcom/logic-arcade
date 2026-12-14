#pragma once
#include <optional>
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
    std::vector<Outgoing> resumeSeat(ConnectionId connection);
    bool logIn(ConnectionId connection, const std::string& accountName);
    bool isLoggedIn(ConnectionId connection) const;

private:
    std::vector<Outgoing> handleCreateRoom(ConnectionId sender, const CreateRoomRequest& request);
    std::vector<Outgoing> handleJoinRoom(ConnectionId sender, const JoinRoomRequest& request);
    std::vector<Outgoing> handleWatchRoom(ConnectionId sender, const WatchRoomRequest& request);
    std::vector<Outgoing> handlePlay(ConnectionId sender);
    std::vector<Outgoing> handleTakeOverSeat(ConnectionId sender);
    std::vector<Outgoing> handleMove(ConnectionId sender, const MoveRequest& request);
    std::vector<Outgoing> handleRoomRequest(ConnectionId sender,
                                            std::vector<Outgoing> (Room::*request)(ConnectionId));
    std::vector<Outgoing> handleLeaveRoom(ConnectionId sender);
    void closeRoomForSpectators(const Room& room, std::vector<Outgoing>& outgoing);
    std::vector<Outgoing> returnToSeat(ConnectionId sender, const std::string& accountName,
                                       const std::string& roomId);
    std::vector<Outgoing> watchRoom(ConnectionId sender, const std::string& roomId);
    std::vector<Outgoing> leaveSpectating(ConnectionId connection);
    bool isSpectating(ConnectionId connection) const;
    std::optional<std::string> findRoomOfAccount(const std::string& accountName) const;
    std::string generateRoomId() const;

    std::unordered_map<std::string, Room> rooms_;
    std::unordered_map<ConnectionId, std::string> roomIdByConnection_;
    std::unordered_map<ConnectionId, std::string> accountNameByConnection_;
};