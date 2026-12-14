#include "protocol.hpp"
#include <nlohmann/json.hpp>

using nlohmann::json;

namespace {
const size_t kMaxDisplayNameLength = 20;
const size_t kMaxMoveValues = 100;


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

std::optional<Move> readMove(const json& parsed) {
    if (!parsed.contains("values") || !parsed["values"].is_array()) return std::nullopt;
    const json& values = parsed["values"];
    if (values.empty() || values.size() > kMaxMoveValues) return std::nullopt;
    Move move;
    for (const json& value : values) {
        if (!value.is_number_integer()) return std::nullopt;
        move.values.push_back(value.get<int>());
    }
    return move;
}

std::optional<ComputerLevel> readComputerLevel(const std::string& levelText) {
    if (levelText == "easy") return ComputerLevel::Easy;
    if (levelText == "medium") return ComputerLevel::Medium;
    if (levelText == "hard") return ComputerLevel::Hard;
    return std::nullopt;
}

std::optional<CreateRoomRequest> readCreateRoom(const json& parsed) {
    std::optional<std::string> gameName = readString(parsed, "game");
    if (!gameName) return std::nullopt;
    CreateRoomRequest request{*gameName, std::nullopt};
    if (!parsed.contains("opponent")) return request;

    std::optional<std::string> opponent = readString(parsed, "opponent");
    if (opponent == std::optional<std::string>("friend")) return request;
    if (opponent != std::optional<std::string>("computer")) return std::nullopt;

    std::optional<std::string> levelText = readString(parsed, "level");
    if (!levelText) return std::nullopt;
    request.computerLevel = readComputerLevel(*levelText);
    if (!request.computerLevel) return std::nullopt;
    return request;
}

std::string statusText(Status status) {
    if (status == Status::Won) return "won";
    if (status == Status::Draw) return "draw";
    return "inProgress";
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
        message.createRoom = readCreateRoom(parsed);
        if (!message.createRoom) return std::nullopt;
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
        std::optional<Move> move = readMove(parsed);
        if (!move) return std::nullopt;
        message.move = MoveRequest{*move};
        return message;
    }

    return std::nullopt;
}

std::string makeJoinedMessage(int playerNumber, const std::string& roomId, const std::string& gameName) {
    return json{{"type", "joined"}, {"playerNumber", playerNumber}, {"roomId", roomId}, {"game", gameName}}.dump();
}

std::string makeSeatElsewhereMessage(const std::string& roomId) {
    return json{{"type", "seat_elsewhere"}, {"roomId", roomId}}.dump();
}

std::string makeMovedElsewhereMessage() {
    return json{{"type", "moved_elsewhere"}}.dump();
}

std::string makeSpectatingMessage(const std::string& roomId, const std::string& gameName) {
    return json{{"type", "spectating"}, {"roomId", roomId}, {"game", gameName}}.dump();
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

std::string makeStateMessage(const RoomStateView& view) {
    return json{
        {"type", "state"},
        {"game", view.gameName},
        {"playerToMove", view.playerToMove},
        {"status", statusText(view.result.status)},
        {"winner", view.result.winner},
        {"playerNames", view.playerNames},
        {"playersConnected", view.playersConnected},
        {"playersAreComputer", view.playersAreComputer},
        {"spectatorCount", view.spectatorCount},
        {"rematchRequested", view.rematchRequested},
        {"swapRequested", view.swapRequested},
        {"view", view.gameView}
    }.dump();
}

std::string makeLoggedInMessage(const std::string& username, const std::string& sessionToken) {
    return json{{"type", "logged_in"}, {"username", username}, {"sessionToken", sessionToken}}.dump();
}

std::string makeLoggedOutMessage() {
    return json{{"type", "logged_out"}}.dump();
}