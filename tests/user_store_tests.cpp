#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <stdexcept>
#include "user_store.hpp"

TEST_CASE("a created user can be found by name and by id") {
    UserStore store(":memory:");
    std::optional<std::int64_t> userId = store.createUser("Dana", "hash-of-dana");
    REQUIRE(userId.has_value());

    std::optional<UserRecord> byName = store.findByUsername("Dana");
    REQUIRE(byName.has_value());
    CHECK(byName->id == *userId);
    CHECK(byName->username == "Dana");
    CHECK(byName->passwordHash == "hash-of-dana");

    std::optional<UserRecord> byId = store.findById(*userId);
    REQUIRE(byId.has_value());
    CHECK(byId->username == "Dana");
}

TEST_CASE("two users get different ids") {
    UserStore store(":memory:");
    std::optional<std::int64_t> firstId = store.createUser("Dana", "first");
    std::optional<std::int64_t> secondId = store.createUser("Ron", "second");
    REQUIRE(firstId.has_value());
    REQUIRE(secondId.has_value());
    CHECK(*firstId != *secondId);
}

TEST_CASE("an unknown user is not found") {
    UserStore store(":memory:");
    CHECK_FALSE(store.findByUsername("Nobody").has_value());
    CHECK_FALSE(store.findById(12345).has_value());
}

TEST_CASE("a duplicate username is rejected even when the letter case differs") {
    UserStore store(":memory:");
    REQUIRE(store.createUser("Dana", "first").has_value());
    CHECK_FALSE(store.createUser("Dana", "second").has_value());
    CHECK_FALSE(store.createUser("dana", "third").has_value());

    std::optional<UserRecord> found = store.findByUsername("DANA");
    REQUIRE(found.has_value());
    CHECK(found->passwordHash == "first");
}

TEST_CASE("users survive closing and reopening a database file") {
    const std::filesystem::path databasePath =
        std::filesystem::temp_directory_path() / "games_site_user_store_test.db";
    std::filesystem::remove(databasePath);
    {
        UserStore store(databasePath.string());
        REQUIRE(store.createUser("Dana", "hash-of-dana").has_value());
    }
    {
        UserStore reopenedStore(databasePath.string());
        std::optional<UserRecord> found = reopenedStore.findByUsername("Dana");
        REQUIRE(found.has_value());
        CHECK(found->passwordHash == "hash-of-dana");
    }
    std::filesystem::remove(databasePath);
}

TEST_CASE("opening a database in a missing folder throws") {
    CHECK_THROWS_AS(UserStore("C:\\no_such_folder_for_tests\\users.db"), std::runtime_error);
}

TEST_CASE("a session finds its user until it expires") {
    UserStore store(":memory:");
    std::optional<std::int64_t> userId = store.createUser("Dana", "hash-of-dana");
    REQUIRE(userId.has_value());
    store.createSession("token-a", *userId, 1000);

    std::optional<UserRecord> found = store.findUserBySession("token-a", 999);
    REQUIRE(found.has_value());
    CHECK(found->username == "Dana");
    CHECK_FALSE(store.findUserBySession("token-a", 1000).has_value());
    CHECK_FALSE(store.findUserBySession("unknown-token", 999).has_value());
}

TEST_CASE("deleted and expired sessions are removed") {
    UserStore store(":memory:");
    std::optional<std::int64_t> userId = store.createUser("Dana", "hash-of-dana");
    REQUIRE(userId.has_value());
    store.createSession("token-a", *userId, 1000);
    store.createSession("token-b", *userId, 2000);

    store.deleteSession("token-a");
    CHECK_FALSE(store.findUserBySession("token-a", 500).has_value());
    CHECK(store.findUserBySession("token-b", 500).has_value());

    store.deleteExpiredSessions(2000);
    CHECK_FALSE(store.findUserBySession("token-b", 500).has_value());
}