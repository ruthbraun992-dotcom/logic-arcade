#include "account_service.hpp"
#include <chrono>
#include <random>
#include <stdexcept>
#include "password_hasher.hpp"
namespace {
const size_t kMinUsernameLength = 3;
const size_t kMaxUsernameLength = 20;
const size_t kMinPasswordLength = 8;
const size_t kMaxPasswordLength = 128;
const size_t kSessionTokenBytes = 32;
const std::chrono::hours kSessionDuration{24 * 30};

std::int64_t secondsSinceEpoch() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string generateSessionToken() {
    static const char kHexDigits[] = "0123456789abcdef";
    std::random_device randomSource;
    std::uniform_int_distribution<int> pickByte(0, 255);
    std::string token;
    for (size_t byteIndex = 0; byteIndex < kSessionTokenBytes; ++byteIndex) {
        const int byteValue = pickByte(randomSource);
        token += kHexDigits[byteValue >> 4];
        token += kHexDigits[byteValue & 0x0F];
    }
    return token;
}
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
        std::optional<std::int64_t> userId = userStore_.createUser(request.username, passwordHash);
        if (!userId) return failure("username taken");
        return {request.username, "", createSessionFor(*userId)};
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
        std::lock_guard<std::mutex> lock(userStoreMutex_);
        return {record->username, "", createSessionFor(record->id)};
    } catch (const std::runtime_error&) {
        return failure("server error");
    }
}

std::string AccountService::createSessionFor(std::int64_t userId) {
    const std::int64_t now = secondsSinceEpoch();
    const std::int64_t expiresAt =
        now + std::chrono::duration_cast<std::chrono::seconds>(kSessionDuration).count();
    const std::string token = generateSessionToken();
    userStore_.deleteExpiredSessions(now);
    userStore_.createSession(token, userId, expiresAt);
    return token;
}

AuthResult AccountService::resumeSession(const ResumeSessionRequest& request) {
    if (request.token.size() != kSessionTokenBytes * 2) return failure("session expired");
    try {
        std::lock_guard<std::mutex> lock(userStoreMutex_);
        std::optional<UserRecord> record = userStore_.findUserBySession(request.token, secondsSinceEpoch());
        if (!record) return failure("session expired");
        return {record->username, "", request.token};
    } catch (const std::runtime_error&) {
        return failure("server error");
    }
}

bool AccountService::logout(const LogoutRequest& request) {
    try {
        std::lock_guard<std::mutex> lock(userStoreMutex_);
        userStore_.deleteSession(request.token);
        return true;
    } catch (const std::runtime_error&) {
        return false;
    }
}