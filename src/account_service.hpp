#pragma once
#include <mutex>
#include <optional>
#include <string>
#include "protocol.hpp"
#include "user_store.hpp"

struct AuthResult {
    std::optional<std::string> username;
    std::string errorReason;
};

class AccountService {
public:
    AccountService(UserStore& userStore, std::string inviteCode);
    AuthResult registerAccount(const RegisterRequest& request);
    AuthResult login(const LoginRequest& request);

private:
    UserStore& userStore_;
    std::string inviteCode_;
    std::string unknownUserHash_;
    std::mutex userStoreMutex_;
};