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

}

std::optional<ClientMessage> parseClientMessage(const std::string& text) {
    json parsed = json::parse(text, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("type") || !parsed["type"].is_string()) {
        return std::nullopt;
    }

    ClientMessage message;
    const std::string type = parsed["type"];

        if (type == "join" || type == "create_room") {
        std::optional<std::string> displayName = readDisplayName(parsed);
        if (!displayName) return std::nullopt;
        if (type == "join") {
            message.join = JoinRequest{*displayName};
        } else {
            message.createRoom = JoinRequest{*displayName};
        }
        return message;
    }

    if (type == "join_room") {
        std::optional<std::string> displayName = readDisplayName(parsed);
        if (!displayName) return std::nullopt;
        if (!parsed.contains("roomId") || !parsed["roomId"].is_string()) {
            return std::nullopt;
        }
        message.joinRoom = JoinRoomRequest{parsed["roomId"].get<std::string>(), *displayName};
        return message;
    }

    if (type == "rejoin_room") {
        if (!parsed.contains("roomId") || !parsed["roomId"].is_string()) return std::nullopt;
        if (!parsed.contains("token") || !parsed["token"].is_string()) return std::nullopt;
        message.rejoinRoom = RejoinRoomRequest{parsed["roomId"].get<std::string>(),
                                               parsed["token"].get<std::string>()};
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

std::string makeJoinedMessage(int playerNumber, const std::string& token) {
    return json{{"type", "joined"}, {"playerNumber", playerNumber}, {"token", token}}.dump();
}

std::string makeRoomCreatedMessage(const std::string& roomId) {
    return json{{"type", "room_created"}, {"roomId", roomId}}.dump();
}

std::string makeErrorMessage(const std::string& reason) {
    return json{{"type", "error"}, {"reason", reason}}.dump();
}

std::string makeStateMessage(const std::array<int, 9>& board, int playerToMove, const Result& result,
                             const std::array<std::string, 2>& playerNames,
                             const std::array<bool, 2>& playersConnected) {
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
        {"playersConnected", playersConnected}
      }.dump();
}