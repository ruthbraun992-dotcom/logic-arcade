#include "protocol.hpp"
#include <nlohmann/json.hpp>

using nlohmann::json;

namespace {
const size_t kMaxDisplayNameLength = 20;


std::optional<std::string> readDisplayName(const json& parsed) {
    if (!parsed.contains("displayName") || !parsed["displayName"].is_string()) {
        return std::nullopt;
    }
    std::string displayName = parsed["displayName"];
    if (displayName.empty() || displayName.size() > kMaxDisplayNameLength) {
        return std::nullopt;
    }
    return displayName;
}
std::optional<std::string> readString(const json& parsed, const char* key) {
    if (!parsed.contains(key) || !parsed[key].is_string()) return std::nullopt;
    return parsed[key].get<std::string>();
}
}

std::optional<ClientMessage> parseClientMessage(const std::string& text) {
    json parsed = json::parse(text, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("type") || !parsed["type"].is_string()) {
        return std::nullopt;
    }

    ClientMessage message;
    const std::string type = parsed["type"];

    if (type == "join") {
        std::optional<std::string> displayName = readDisplayName(parsed);
        if (!displayName) return std::nullopt;
        message.join = JoinRequest{*displayName};
        return message;
    }

    if (type == "create_room") {
        message.createRoom = CreateRoomRequest{};
        return message;
    }
    if (type == "join_room") {
        std::optional<std::string> roomId = readString(parsed, "roomId");
        if (!roomId) return std::nullopt;
        message.joinRoom = JoinRoomRequest{*roomId};
        return message;
    }

    if (type == "take_over_seat") {
        message.takeOverSeat = TakeOverSeatRequest{};
        return message;
    }

    if (type == "watch_room") {
        std::optional<std::string> roomId = readString(parsed, "roomId");
        if (!roomId) return std::nullopt;
        message.watchRoom = WatchRoomRequest{*roomId};
        return message;
    }

    if (type == "play") {
        message.play = PlayRequest{};
        return message;
    }

    if (type == "rematch") {
        message.rematch = RematchRequest{};
        return message;
    }

    if (type == "swap") {
        message.swap = SwapRequest{};
        return message;
    }

    if (type == "decline_rematch") {
        message.declineRematch = DeclineRematchRequest{};
        return message;
    }

    if (type == "decline_swap") {
        message.declineSwap = DeclineSwapRequest{};
        return message;
    }

    if (type == "leave_room") {
        message.leaveRoom = LeaveRoomRequest{};
        return message;
    }
        if (type == "register") {
        std::optional<std::string> username = readString(parsed, "username");
        std::optional<std::string> password = readString(parsed, "password");
        std::optional<std::string> inviteCode = readString(parsed, "inviteCode");
        if (!username || !password || !inviteCode) return std::nullopt;
        message.registerAccount = RegisterRequest{*username, *password, *inviteCode};
        return message;
    }

    if (type == "login") {
        std::optional<std::string> username = readString(parsed, "username");
        std::optional<std::string> password = readString(parsed, "password");
        if (!username || !password) return std::nullopt;
        message.login = LoginRequest{*username, *password};
               return message;
    }

    if (type == "resume_session") {
        std::optional<std::string> token = readString(parsed, "token");
        if (!token) return std::nullopt;
        message.resumeSession = ResumeSessionRequest{*token};
        return message;
    }

    if (type == "logout") {
        std::optional<std::string> token = readString(parsed, "token");
        if (!token) return std::nullopt;
        message.logout = LogoutRequest{*token};
        return message;
    }

    if (type == "move") {
        if (!parsed.contains("cell") || !parsed["cell"].is_number_integer()) {
            return std::nullopt;
        }
        message.move = MoveRequest{Move{{parsed["cell"].get<int>()}}};
        return message;
    }

    return std::nullopt;
}

std::string makeJoinedMessage(int playerNumber, const std::string& roomId) {
    return json{{"type", "joined"}, {"playerNumber", playerNumber}, {"roomId", roomId}}.dump();
}

std::string makeSeatElsewhereMessage(const std::string& roomId) {
    return json{{"type", "seat_elsewhere"}, {"roomId", roomId}}.dump();
}

std::string makeMovedElsewhereMessage() {
    return json{{"type", "moved_elsewhere"}}.dump();
}

std::string makeSpectatingMessage(const std::string& roomId) {
    return json{{"type", "spectating"}, {"roomId", roomId}}.dump();
}

std::string makeRoomClosedMessage() {
    return json{{"type", "room_closed"}}.dump();
}

std::string makeLeftRoomMessage() {
    return json{{"type", "left_room"}}.dump();
}

std::string makeRoomCreatedMessage(const std::string& roomId) {
    return json{{"type", "room_created"}, {"roomId", roomId}}.dump();
}

std::string makeErrorMessage(const std::string& reason) {
    return json{{"type", "error"}, {"reason", reason}}.dump();
}

std::string makeStateMessage(const std::array<int, 9>& board, int playerToMove, const Result& result,
                             const std::array<std::string, 2>& playerNames,
                             const std::array<bool, 2>& playersConnected,
                             int spectatorCount,
                             const std::array<bool, 2>& rematchRequested,
                             const std::array<bool, 2>& swapRequested) {
    std::string status = "inProgress";
    if (result.status == Status::Won) status = "won";
    if (result.status == Status::Draw) status = "draw";
    return json{
        {"type", "state"},
        {"board", board},
        {"playerToMove", playerToMove},
        {"status", status},
        {"winner", result.winner},
        {"playerNames", playerNames},
        {"playersConnected", playersConnected},
        {"spectatorCount", spectatorCount},
        {"rematchRequested", rematchRequested},
        {"swapRequested", swapRequested}
      }.dump();
}

std::string makeLoggedInMessage(const std::string& username, const std::string& sessionToken) {
    return json{{"type", "logged_in"}, {"username", username}, {"sessionToken", sessionToken}}.dump();
}

std::string makeLoggedOutMessage() {
    return json{{"type", "logged_out"}}.dump();
}