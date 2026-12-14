#include <catch2/catch_test_macros.hpp>
#include "account_service.hpp"

namespace {
const std::string kInviteCode = "family-code";
const std::string kPassword = "long-enough-password";
}

TEST_CASE("registering then logging in returns the stored username") {
    UserStore store(":memory:");
    AccountService service(store, kInviteCode);

    AuthResult registered = service.registerAccount({"Dana", kPassword, kInviteCode});
    REQUIRE(registered.username.has_value());
    CHECK(*registered.username == "Dana");

    AuthResult loggedIn = service.login({"dana", kPassword});
    REQUIRE(loggedIn.username.has_value());
    CHECK(*loggedIn.username == "Dana");
}

TEST_CASE("registration is rejected for a wrong invite code, a bad username or a bad password") {
    UserStore store(":memory:");
    AccountService service(store, kInviteCode);

    CHECK(service.registerAccount({"Dana", kPassword, "wrong"}).errorReason == "wrong invite code");
    CHECK(service.registerAccount({"ab", kPassword, kInviteCode}).errorReason == "invalid username");
    CHECK(service.registerAccount({"bad name", kPassword, kInviteCode}).errorReason == "invalid username");
    CHECK(service.registerAccount({"Dana", "short", kInviteCode}).errorReason == "invalid password");
    CHECK(service.login({"Dana", kPassword}).errorReason == "wrong username or password");
}

TEST_CASE("a taken username is rejected in any letter case and login failures look the same") {
    UserStore store(":memory:");
    AccountService service(store, kInviteCode);
    service.registerAccount({"Dana", kPassword, kInviteCode});

    CHECK(service.registerAccount({"dana", kPassword, kInviteCode}).errorReason == "username taken");
    CHECK(service.login({"Dana", "another-password"}).errorReason == "wrong username or password");
    CHECK(service.login({"Nobody", kPassword}).errorReason == "wrong username or password");
}
TEST_CASE("login returns a session token that resumes the same account") {
    UserStore store(":memory:");
    AccountService service(store, kInviteCode);

    AuthResult registered = service.registerAccount({"Dana", kPassword, kInviteCode});
    CHECK(registered.sessionToken.size() == 64);

    AuthResult loggedIn = service.login({"dana", kPassword});
    REQUIRE(loggedIn.username.has_value());
    CHECK(loggedIn.sessionToken.size() == 64);
    CHECK(loggedIn.sessionToken != registered.sessionToken);

    AuthResult resumed = service.resumeSession({loggedIn.sessionToken});
    REQUIRE(resumed.username.has_value());
    CHECK(*resumed.username == "Dana");
}

TEST_CASE("a logged out or unknown session cannot be resumed") {
    UserStore store(":memory:");
    AccountService service(store, kInviteCode);
    const std::string token = service.registerAccount({"Dana", kPassword, kInviteCode}).sessionToken;

    CHECK(service.logout({token}));
    CHECK(service.resumeSession({token}).errorReason == "session expired");
    CHECK(service.resumeSession({"too-short"}).errorReason == "session expired");
    CHECK(service.resumeSession({std::string(64, 'a')}).errorReason == "session expired");
}