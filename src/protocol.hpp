#pragma once
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "game.hpp"

struct JoinRequest {
    std::string displayName;
};

struct CreateRoomRequest {
    std::string gameName;
    std::optional<ComputerLevel> computerLevel;
};

struct JoinRoomRequest {
    std::string roomId;
};

struct TakeOverSeatRequest {};

struct WatchRoomRequest {
    std::string roomId;
};

struct PlayRequest {};

struct RematchRequest {};

struct SwapRequest {};

struct DeclineRematchRequest {};

struct DeclineSwapRequest {};

struct LeaveRoomRequest {};

struct RegisterRequest {
    std::string username;
    std::string password;
    std::string inviteCode;
};

struct LoginRequest {
    std::string username;
      std::string password;
};

struct ResumeSessionRequest {
    std::string token;
};

struct LogoutRequest {
    std::string token;
};
struct MoveRequest {
    Move move;
};

struct ClientMessage {
    std::optional<JoinRequest> join;
    std::optional<MoveRequest> move;
    std::optional<CreateRoomRequest> createRoom;
    std::optional<JoinRoomRequest> joinRoom;
    std::optional<TakeOverSeatRequest> takeOverSeat;
    std::optional<RegisterRequest> registerAccount;
    std::optional<LoginRequest> login;
    std::optional<ResumeSessionRequest> resumeSession;
    std::optional<LogoutRequest> logout;
    std::optional<WatchRoomRequest> watchRoom;
    std::optional<PlayRequest> play;
    std::optional<RematchRequest> rematch;
    std::optional<SwapRequest> swap;
    std::optional<DeclineRematchRequest> declineRematch;
    std::optional<DeclineSwapRequest> declineSwap;
    std::optional<LeaveRoomRequest> leaveRoom;
};

struct RoomStateView {
    std::string gameName;
    int playerToMove = 0;
    Result result;
    std::vector<std::string> playerNames;
    std::vector<bool> playersConnected;
    std::vector<bool> playersAreComputer;
    int spectatorCount = 0;
    std::vector<bool> rematchRequested;
    std::vector<bool> swapRequested;
    nlohmann::json gameView;
};

std::optional<ClientMessage> parseClientMessage(const std::string& text);

std::string makeJoinedMessage(int playerNumber, const std::string& roomId = "", const std::string& gameName = "");
std::string makeSeatElsewhereMessage(const std::string& roomId);
std::string makeMovedElsewhereMessage();
std::string makeSpectatingMessage(const std::string& roomId, const std::string& gameName = "");
std::string makeRoomClosedMessage();
std::string makeLeftRoomMessage();
std::string makeRoomCreatedMessage(const std::string& roomId);
std::string makeLoggedInMessage(const std::string& username, const std::string& sessionToken);
std::string makeLoggedOutMessage();
std::string makeErrorMessage(const std::string& reason);
std::string makeStateMessage(const RoomStateView& view);