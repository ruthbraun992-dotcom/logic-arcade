#include "account_service.hpp"
#include <stdexcept>
#include "password_hasher.hpp"

namespace {
const size_t kMinUsernameLength = 3;
const size_t kMaxUsernameLength = 20;
const size_t kMinPasswordLength = 8;
const size_t kMaxPasswordLength = 128;

AuthResult failure(const std::string& reason) {
    return {std::nullopt, reason};
}

bool isAllowedUsernameCharacter(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           (character >= '0' && character <= '9') || character == '_';
}

bool isValidUsername(const std::string& username) {
    if (username.size() < kMinUsernameLength || username.size() > kMaxUsernameLength) return false;
    for (char character : username) {
        if (!isAllowedUsernameCharacter(character)) return false;
    }
    return true;
}
}

AccountService::AccountService(UserStore& userStore, std::string inviteCode)
    : userStore_(userStore),
      inviteCode_(std::move(inviteCode)),
      unknownUserHash_(hashPassword("placeholder-for-unknown-users")) {}

AuthResult AccountService::registerAccount(const RegisterRequest& request) {
    if (request.inviteCode != inviteCode_) return failure("wrong invite code");
    if (!isValidUsername(request.username)) return failure("invalid username");
    if (request.password.size() < kMinPasswordLength || request.password.size() > kMaxPasswordLength) {
        return failure("invalid password");
    }
    try {
        const std::string passwordHash = hashPassword(request.password);
        std::lock_guard<std::mutex> lock(userStoreMutex_);
        if (!userStore_.createUser(request.username, passwordHash)) return failure("username taken");
        return {request.username, ""};
    } catch (const std::runtime_error&) {
        return failure("server error");
    }
}

AuthResult AccountService::login(const LoginRequest& request) {
    const std::string rejection = "wrong username or password";
    if (request.username.size() > kMaxUsernameLength || request.password.size() > kMaxPasswordLength) {
        return failure(rejection);
    }
    try {
        std::optional<UserRecord> record;
        {
            std::lock_guard<std::mutex> lock(userStoreMutex_);
            record = userStore_.findByUsername(request.username);
        }
        const std::string& hashToCheck = record ? record->passwordHash : unknownUserHash_;
        const bool passwordMatches = verifyPassword(request.password, hashToCheck);
        if (!record || !passwordMatches) return failure(rejection);
        return {record->username, ""};
    } catch (const std::runtime_error&) {
        return failure("server error");
    }
}