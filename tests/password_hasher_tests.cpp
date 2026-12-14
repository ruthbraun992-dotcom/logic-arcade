#include <catch2/catch_test_macros.hpp>
#include "password_hasher.hpp"

TEST_CASE("a password verifies against its own hash") {
    const std::string hash = hashPassword("correct horse");
    CHECK(hash.rfind("$argon2id$", 0) == 0);
    CHECK(verifyPassword("correct horse", hash));
}

TEST_CASE("a wrong password does not verify") {
    const std::string hash = hashPassword("correct horse");
    CHECK_FALSE(verifyPassword("wrong horse", hash));
    CHECK_FALSE(verifyPassword("", hash));
}

TEST_CASE("hashing the same password twice gives different hashes that both verify") {
    const std::string firstHash = hashPassword("same password");
    const std::string secondHash = hashPassword("same password");
    CHECK(firstHash != secondHash);
    CHECK(verifyPassword("same password", firstHash));
    CHECK(verifyPassword("same password", secondHash));
}

TEST_CASE("a malformed stored hash never verifies") {
    CHECK_FALSE(verifyPassword("anything", ""));
    CHECK_FALSE(verifyPassword("anything", "not a hash"));
}

TEST_CASE("a password with non ascii bytes works") {
    const std::string password = "pass\xC3\xA4word";
    const std::string hash = hashPassword(password);
    CHECK(verifyPassword(password, hash));
    CHECK_FALSE(verifyPassword("passaword", hash));
}