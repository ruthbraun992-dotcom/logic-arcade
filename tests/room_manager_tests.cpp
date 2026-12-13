#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include "room_manager.hpp"

using nlohmann::json;

namespace {
std::string createRoomText(const std::string& displayName) {
    return json{{"type", "create_room"}, {"displayName", displayName}}.dump();
}

std::string joinRoomText(const std::string& roomId, const std::string& displayName) {
    return json{{"type", "join_room"}, {"roomId", roomId}, {"displayName", displayName}}.dump();
}

std::string moveText(int cell) {
    return json{{"type", "move"}, {"cell", cell}}.dump();
}

std::string rejoinRoomText(const std::string& roomId, const std::string& token) {
    return json{{"type", "rejoin_room"}, {"roomId", roomId}, {"token", token}}.dump();
}

std::string typeOf(const Outgoing& message) {
    json parsed = json::parse(message.text);
    return parsed["type"].get<std::string>();
}

std::string reasonOf(const Outgoing& message) {
    json parsed = json::parse(message.text);
    return parsed["reason"].get<std::string>();
}

std::string roomIdFrom(const std::vector<Outgoing>& outgoing) {
    for (const Outgoing& message : outgoing) {
        json parsed = json::parse(message.text);
        if (parsed["type"] == "room_created") return parsed["roomId"].get<std::string>();
    }
    return "";
}
std::string tokenFrom(const std::vector<Outgoing>& outgoing) {
    for (const Outgoing& message : outgoing) {
        json parsed = json::parse(message.text);
        if (parsed["type"] == "joined") return parsed["token"].get<std::string>();
    }
    return "";
}
}

TEST_CASE("creating a room returns its id, the seat and the state") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = manager.handleMessage(1, createRoomText("Dana"));

    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "room_created");
    CHECK(typeOf(outgoing[1]) == "joined");
    CHECK(typeOf(outgoing[2]) == "state");
    CHECK(roomIdFrom(outgoing).size() == 10);
}

TEST_CASE("two created rooms get different ids") {
    RoomManager manager;
    std::string firstId = roomIdFrom(manager.handleMessage(1, createRoomText("A")));
    std::string secondId = roomIdFrom(manager.handleMessage(2, createRoomText("B")));
    CHECK(firstId != secondId);
}

TEST_CASE("joining an existing room gives the second seat and updates both players") {
    RoomManager manager;
    std::string roomId = roomIdFrom(manager.handleMessage(1, createRoomText("Dana")));

    std::vector<Outgoing> outgoing = manager.handleMessage(2, joinRoomText(roomId, "Ron"));

    REQUIRE(outgoing.size() == 3);
    CHECK(outgoing[0].target == 2);
    CHECK(typeOf(outgoing[0]) == "joined");
    CHECK(typeOf(outgoing[1]) == "state");
    CHECK(typeOf(outgoing[2]) == "state");
}

TEST_CASE("joining a missing room is rejected") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = manager.handleMessage(1, joinRoomText("nosuchroom", "Dana"));

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "room not found");
}

TEST_CASE("joining a full room is rejected") {
    RoomManager manager;
    std::string roomId = roomIdFrom(manager.handleMessage(1, createRoomText("A")));
    manager.handleMessage(2, joinRoomText(roomId, "B"));

    std::vector<Outgoing> outgoing = manager.handleMessage(3, joinRoomText(roomId, "C"));

    REQUIRE(outgoing.size() == 1);
    CHECK(outgoing[0].target == 3);
    CHECK(reasonOf(outgoing[0]) == "room is full");
}

TEST_CASE("a connection cannot create or join a second room") {
    RoomManager manager;
    std::string roomId = roomIdFrom(manager.handleMessage(1, createRoomText("A")));

    std::vector<Outgoing> createAgain = manager.handleMessage(1, createRoomText("A"));
    std::vector<Outgoing> joinOwn = manager.handleMessage(1, joinRoomText(roomId, "A"));

    REQUIRE(createAgain.size() == 1);
    CHECK(reasonOf(createAgain[0]) == "already in a room");
    REQUIRE(joinOwn.size() == 1);
    CHECK(reasonOf(joinOwn[0]) == "already in a room");
}

TEST_CASE("a move without a room is rejected") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = manager.handleMessage(1, moveText(0));

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "join a room before moving");
}

TEST_CASE("the old join message is rejected") {
    RoomManager manager;
    std::string text = json{{"type", "join"}, {"displayName", "Dana"}}.dump();
    std::vector<Outgoing> outgoing = manager.handleMessage(1, text);

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "create or join a room first");
}

TEST_CASE("a move in one room does not reach the other room") {
    RoomManager manager;
    std::string firstRoomId = roomIdFrom(manager.handleMessage(1, createRoomText("A1")));
    manager.handleMessage(2, joinRoomText(firstRoomId, "A2"));
    std::string secondRoomId = roomIdFrom(manager.handleMessage(3, createRoomText("B1")));
    manager.handleMessage(4, joinRoomText(secondRoomId, "B2"));

    std::vector<Outgoing> outgoing = manager.handleMessage(1, moveText(0));

    REQUIRE(outgoing.size() == 2);
    for (const Outgoing& message : outgoing) {
        CHECK((message.target == 1 || message.target == 2));
        CHECK(typeOf(message) == "state");
    }
}

TEST_CASE("disconnecting an unknown connection does nothing") {
    RoomManager manager;
    CHECK(manager.handleDisconnect(99).empty());
}

TEST_CASE("creating a room above the limit is rejected") {
    RoomManager manager;
    for (std::size_t index = 0; index < kMaxRooms; ++index) {
        manager.handleMessage(static_cast<ConnectionId>(index + 1), createRoomText("Player"));
    }
    ConnectionId extraConnection = static_cast<ConnectionId>(kMaxRooms + 1);

    std::vector<Outgoing> outgoing = manager.handleMessage(extraConnection, createRoomText("Late"));

    REQUIRE(outgoing.size() == 1);
    CHECK(outgoing[0].target == extraConnection);
    CHECK(reasonOf(outgoing[0]) == "all rooms are full, please try again later");
}
TEST_CASE("a disconnected seat stays reserved until the hold duration passes") {
    RoomManager manager;
    std::string roomId = roomIdFrom(manager.handleMessage(1, createRoomText("A")));
    manager.handleMessage(2, joinRoomText(roomId, "B"));
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(2, disconnectTime);

    std::vector<Outgoing> whileReserved = manager.handleMessage(3, joinRoomText(roomId, "C"));
    REQUIRE(whileReserved.size() == 1);
    CHECK(reasonOf(whileReserved[0]) == "room is full");

    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);
    std::vector<Outgoing> afterExpiry = manager.handleMessage(3, joinRoomText(roomId, "C"));
    REQUIRE(afterExpiry.size() == 3);
    CHECK(typeOf(afterExpiry[0]) == "joined");
}

TEST_CASE("rejoining with the token returns the player to the same seat") {
    RoomManager manager;
    std::vector<Outgoing> created = manager.handleMessage(1, createRoomText("A"));
    std::string roomId = roomIdFrom(created);
    std::string token = tokenFrom(created);
    manager.handleMessage(2, joinRoomText(roomId, "B"));
    manager.handleDisconnect(1);

    std::vector<Outgoing> outgoing = manager.handleMessage(5, rejoinRoomText(roomId, token));
    REQUIRE(outgoing.size() == 3);
    CHECK(outgoing[0].target == 5);
    CHECK(typeOf(outgoing[0]) == "joined");
    CHECK(manager.handleMessage(5, moveText(0)).size() == 2);
}

TEST_CASE("a room slot is freed when its last seat expires") {
    RoomManager manager;
    for (std::size_t index = 0; index < kMaxRooms; ++index) {
        manager.handleMessage(static_cast<ConnectionId>(index + 1), createRoomText("Player"));
    }
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(1, disconnectTime);
    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);
    ConnectionId extraConnection = static_cast<ConnectionId>(kMaxRooms + 1);

    std::vector<Outgoing> outgoing = manager.handleMessage(extraConnection, createRoomText("Late"));

    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "room_created");
}

TEST_CASE("an empty room is deleted after all its seats expire") {
    RoomManager manager;
    std::string roomId = roomIdFrom(manager.handleMessage(1, createRoomText("A")));
    manager.handleMessage(2, joinRoomText(roomId, "B"));
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(1, disconnectTime);
    manager.handleDisconnect(2, disconnectTime);
    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);

    std::vector<Outgoing> outgoing = manager.handleMessage(3, joinRoomText(roomId, "C"));

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "room not found");
}