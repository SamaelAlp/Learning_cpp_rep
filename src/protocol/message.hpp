#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace chat::protocol {

// ═══════════════════════════════════════════════════════════════
// Типы сообщений протокола (Этап 13)
// ═══════════════════════════════════════════════════════════════
//
// Протокол IRC-совместимый. Сообщения делятся на:
//   1. Команды клиента (ClientCommand)
//   2. Ответы сервера (ServerReply)
//
// Каждая команда/ответ — это вариант (variant) с конкретными полями.

// ─── Команды клиента ─────────────────────────────────────────
struct NickCommand {
    std::string nickname;
};

struct UserCommand {
    std::string username;
    std::string realname;
};

struct JoinCommand {
    std::string channel;  // начинается с # или &
};

struct PartCommand {
    std::string channel;
    std::optional<std::string> reason;
};

struct PrivmsgCommand {
    std::string target;   // канал или ник
    std::string text;
};

struct QuitCommand {
    std::optional<std::string> reason;
};

struct PingCommand {
    std::string token;
};

struct UnknownCommand {
    std::string command;
    std::vector<std::string> params;
};

using ClientCommand = std::variant<
    NickCommand,
    UserCommand,
    JoinCommand,
    PartCommand,
    PrivmsgCommand,
    QuitCommand,
    PingCommand,
    UnknownCommand
>;

// ─── Ответы сервера ──────────────────────────────────────────
struct NumericReply {
    uint16_t code;           // 001, 353, 401, etc.
    std::string target;      // ник получателя
    std::vector<std::string> params;
    std::optional<std::string> trailing;
};

struct MessageFromUser {
    std::string nick;
    std::string user;
    std::string host;
    std::string command;     // PRIVMSG, JOIN, PART, QUIT
    std::vector<std::string> params;
    std::optional<std::string> trailing;
};

using ServerReply = std::variant<NumericReply, MessageFromUser>;

// ─── Константы протокола ─────────────────────────────────────
inline constexpr std::size_t MAX_LINE_LENGTH = 512;
inline constexpr std::size_t MAX_NICK_LENGTH = 9;
inline constexpr std::size_t MAX_CHANNEL_LENGTH = 50;
inline constexpr std::size_t MAX_TEXT_LENGTH = 350;
inline constexpr std::string_view LINE_DELIMITER = "\r\n";

} // namespace chat::protocol