#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include "room_manager.hpp"

using nlohmann::json;

namespace {
std::string createRoomText() {
    return json{{"type", "create_room"}}.dump();
}

std::string joinRoomText(const std::string& roomId) {
    return json{{"type", "join_room"}, {"roomId", roomId}}.dump();
}

std::vector<Outgoing> createRoom(RoomManager& manager, ConnectionId connection, const std::string& accountName) {
    manager.logIn(connection, accountName);
    return manager.handleMessage(connection, createRoomText());
}

std::vector<Outgoing> joinRoom(RoomManager& manager, ConnectionId connection, const std::string& roomId,
                               const std::string& accountName) {
    manager.logIn(connection, accountName);
    return manager.handleMessage(connection, joinRoomText(roomId));
}

std::string moveText(int cell) {
    return json{{"type", "move"}, {"cell", cell}}.dump();
}

std::string takeOverText() {
    return json{{"type", "take_over_seat"}}.dump();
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

}

TEST_CASE("creating a room returns its id, the seat and the state") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = createRoom(manager, 1, "Dana");

    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "room_created");
    CHECK(typeOf(outgoing[1]) == "joined");
    CHECK(typeOf(outgoing[2]) == "state");
    CHECK(roomIdFrom(outgoing).size() == 10);
}

TEST_CASE("two created rooms get different ids") {
    RoomManager manager;
    std::string firstId = roomIdFrom(createRoom(manager, 1, "A"));
    std::string secondId = roomIdFrom(createRoom(manager, 2, "B"));
    CHECK(firstId != secondId);
}

TEST_CASE("joining an existing room gives the second seat and updates both players") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));

    std::vector<Outgoing> outgoing = joinRoom(manager, 2, roomId, "Ron");

    REQUIRE(outgoing.size() == 3);
    CHECK(outgoing[0].target == 2);
    CHECK(typeOf(outgoing[0]) == "joined");
    CHECK(typeOf(outgoing[1]) == "state");
    CHECK(typeOf(outgoing[2]) == "state");
}

TEST_CASE("joining a missing room is rejected") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = joinRoom(manager, 1, "nosuchroom", "Dana");

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "room not found");
}

TEST_CASE("joining a full room is rejected") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "A"));
    joinRoom(manager, 2, roomId, "B");

    std::vector<Outgoing> outgoing = joinRoom(manager, 3, roomId, "C");

    REQUIRE(outgoing.size() == 1);
    CHECK(outgoing[0].target == 3);
    CHECK(reasonOf(outgoing[0]) == "room is full");
}

TEST_CASE("a connection cannot create or join a second room") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "A"));

    std::vector<Outgoing> createAgain = createRoom(manager, 1, "A");
    std::vector<Outgoing> joinOwn = joinRoom(manager, 1, roomId, "A");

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
    std::string firstRoomId = roomIdFrom(createRoom(manager, 1, "A1"));
    joinRoom(manager, 2, firstRoomId, "A2");
    std::string secondRoomId = roomIdFrom(createRoom(manager, 3, "B1"));
    joinRoom(manager, 4, secondRoomId, "B2");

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
        createRoom(manager, static_cast<ConnectionId>(index + 1), "Player" + std::to_string(index));
    }
    ConnectionId extraConnection = static_cast<ConnectionId>(kMaxRooms + 1);

    std::vector<Outgoing> outgoing = createRoom(manager, extraConnection, "Late");

    REQUIRE(outgoing.size() == 1);
    CHECK(outgoing[0].target == extraConnection);
    CHECK(reasonOf(outgoing[0]) == "all rooms are full, please try again later");
}
TEST_CASE("a disconnected seat stays reserved until the hold duration passes") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "A"));
    joinRoom(manager, 2, roomId, "B");
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(2, disconnectTime);

    std::vector<Outgoing> whileReserved = joinRoom(manager, 3, roomId, "C");
    REQUIRE(whileReserved.size() == 1);
    CHECK(reasonOf(whileReserved[0]) == "room is full");

    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);
    std::vector<Outgoing> afterExpiry = joinRoom(manager, 3, roomId, "C");
    REQUIRE(afterExpiry.size() == 3);
    CHECK(typeOf(afterExpiry[0]) == "joined");
}

TEST_CASE("a returning account gets its disconnected seat back after login") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    manager.handleMessage(1, moveText(0));
    manager.handleDisconnect(1);

    manager.logIn(5, "Dana");
    std::vector<Outgoing> outgoing = manager.resumeSeat(5);
    REQUIRE(outgoing.size() == 3);
    CHECK(outgoing[0].target == 5);
    CHECK(typeOf(outgoing[0]) == "joined");
    CHECK(json::parse(outgoing[0].text)["roomId"] == roomId);
    CHECK(manager.handleMessage(2, moveText(4)).size() == 2);
}

TEST_CASE("resuming without a seat sends nothing") {
    RoomManager manager;
    manager.logIn(1, "Dana");
    CHECK(manager.resumeSeat(1).empty());
}

TEST_CASE("a seat connected in another tab is moved only after asking") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");

    manager.logIn(5, "Dana");
    std::vector<Outgoing> asked = manager.resumeSeat(5);
    REQUIRE(asked.size() == 1);
    CHECK(typeOf(asked[0]) == "seat_elsewhere");

    std::vector<Outgoing> moved = manager.handleMessage(5, takeOverText());
    REQUIRE(moved.size() == 4);
    CHECK(moved[0].target == 1);
    CHECK(typeOf(moved[0]) == "moved_elsewhere");
    CHECK(moved[1].target == 5);
    CHECK(typeOf(moved[1]) == "joined");

    CHECK(reasonOf(manager.handleMessage(1, moveText(0))[0]) == "join a room before moving");
    CHECK(manager.handleMessage(5, moveText(0)).size() == 2);
    CHECK(manager.handleDisconnect(1).empty());
}

TEST_CASE("an account with a seat cannot create or join another room") {
    RoomManager manager;
    createRoom(manager, 1, "Dana");
    std::string otherRoomId = roomIdFrom(createRoom(manager, 2, "Ron"));
    manager.handleDisconnect(1);

    std::vector<Outgoing> create = createRoom(manager, 3, "Dana");
    REQUIRE(create.size() == 1);
    CHECK(reasonOf(create[0]) == "already playing in another room");

    std::vector<Outgoing> join = manager.handleMessage(3, joinRoomText(otherRoomId));
    REQUIRE(join.size() == 1);
    CHECK(reasonOf(join[0]) == "already playing in another room");
}

TEST_CASE("opening your own room link returns you to your seat even when the room is full") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    manager.handleDisconnect(1);

    std::vector<Outgoing> outgoing = joinRoom(manager, 3, roomId, "Dana");
    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "joined");
}
TEST_CASE("a room slot is freed when its last seat expires") {
    RoomManager manager;
    for (std::size_t index = 0; index < kMaxRooms; ++index) {
                createRoom(manager, static_cast<ConnectionId>(index + 1), "Player" + std::to_string(index));
    }
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(1, disconnectTime);
    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);
    ConnectionId extraConnection = static_cast<ConnectionId>(kMaxRooms + 1);

    std::vector<Outgoing> outgoing = createRoom(manager, extraConnection, "Late");

    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "room_created");
}

TEST_CASE("an empty room is deleted after all its seats expire") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "A"));
    joinRoom(manager, 2, roomId, "B");
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(1, disconnectTime);
    manager.handleDisconnect(2, disconnectTime);
    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);

    std::vector<Outgoing> outgoing = joinRoom(manager, 3, roomId, "C");

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "room not found");
}
TEST_CASE("creating or joining a room requires login") {
    RoomManager manager;
    std::vector<Outgoing> create = manager.handleMessage(1, createRoomText());
    REQUIRE(create.size() == 1);
    CHECK(reasonOf(create[0]) == "log in first");

    std::string roomId = roomIdFrom(createRoom(manager, 2, "Dana"));
    std::vector<Outgoing> join = manager.handleMessage(3, joinRoomText(roomId));
    REQUIRE(join.size() == 1);
    CHECK(reasonOf(join[0]) == "log in first");
}

TEST_CASE("the account name becomes the display name in the room state") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = createRoom(manager, 1, "Dana");
    REQUIRE(outgoing.size() == 3);
    CHECK(json::parse(outgoing[2].text)["playerNames"][0] == "Dana");
}

TEST_CASE("a connection cannot log in twice and a disconnect clears the login") {
    RoomManager manager;
    CHECK(manager.logIn(1, "Dana"));
    CHECK_FALSE(manager.logIn(1, "Ron"));
    CHECK(manager.isLoggedIn(1));
    manager.handleDisconnect(1);
    CHECK_FALSE(manager.isLoggedIn(1));
}