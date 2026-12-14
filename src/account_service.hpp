#pragma once
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include "protocol.hpp"
#include "user_store.hpp"

struct AuthResult {
    std::optional<std::string> username;
    std::string errorReason;
    std::string sessionToken;
};
class AccountService {
public:
    AccountService(UserStore& userStore, std::string inviteCode);
    AuthResult registerAccount(const RegisterRequest& request);
    AuthResult login(const LoginRequest& request);
    AuthResult resumeSession(const ResumeSessionRequest& request);
    bool logout(const LogoutRequest& request);

private:
    std::string createSessionFor(std::int64_t userId);

    UserStore& userStore_;
    std::string inviteCode_;
    std::string unknownUserHash_;
    std::mutex userStoreMutex_;
};