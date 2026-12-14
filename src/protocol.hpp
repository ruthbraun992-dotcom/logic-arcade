#pragma once
#include <array>
#include <optional>
#include <string>
#include "game.hpp"

struct JoinRequest {
    std::string displayName;
};

struct CreateRoomRequest {};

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

std::optional<ClientMessage> parseClientMessage(const std::string& text);

std::string makeJoinedMessage(int playerNumber, const std::string& roomId = "");
std::string makeSeatElsewhereMessage(const std::string& roomId);
std::string makeMovedElsewhereMessage();
std::string makeSpectatingMessage(const std::string& roomId);
std::string makeRoomClosedMessage();
std::string makeLeftRoomMessage();
std::string makeRoomCreatedMessage(const std::string& roomId);
std::string makeLoggedInMessage(const std::string& username, const std::string& sessionToken);
std::string makeLoggedOutMessage();
std::string makeErrorMessage(const std::string& reason);
std::string makeStateMessage(const std::array<int, 9>& board, int playerToMove, const Result& result,
                             const std::array<std::string, 2>& playerNames = {},
                             const std::array<bool, 2>& playersConnected = {true, true},
                             int spectatorCount = 0,
                             const std::array<bool, 2>& rematchRequested = {false, false},
                             const std::array<bool, 2>& swapRequested = {false, false});