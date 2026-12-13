#pragma once
#include <array>
#include <optional>
#include <string>
#include "game.hpp"

struct JoinRequest {
    std::string displayName;
};

struct JoinRoomRequest {
    std::string roomId;
    std::string displayName;
};

struct RejoinRoomRequest {
    std::string roomId;
    std::string token;
};

struct MoveRequest {
    Move move;
};

struct ClientMessage {
    std::optional<JoinRequest> join;
    std::optional<MoveRequest> move;
    std::optional<JoinRequest> createRoom;
    std::optional<JoinRoomRequest> joinRoom;
    std::optional<RejoinRoomRequest> rejoinRoom;
};

std::optional<ClientMessage> parseClientMessage(const std::string& text);

std::string makeJoinedMessage(int playerNumber, const std::string& token = "");
std::string makeRoomCreatedMessage(const std::string& roomId);
std::string makeErrorMessage(const std::string& reason);
std::string makeStateMessage(const std::array<int, 9>& board, int playerToMove, const Result& result,
                             const std::array<std::string, 2>& playerNames = {},
                             const std::array<bool, 2>& playersConnected = {true, true});