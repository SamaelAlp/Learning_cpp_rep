#include "codec.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace chat::protocol {

std::size_t Codec::find_line_end(std::string_view buffer) {
    for (std::size_t i = 0; i + 1 < buffer.size(); ++i) {
        if (buffer[i] == '\r' && buffer[i + 1] == '\n') {
            return i;
        }
    }
    return std::string_view::npos;
}

DecodeResult Codec::decode(std::string_view buffer) {
    DecodeResult result;
    
    std::size_t line_end = find_line_end(buffer);
    if (line_end == std::string_view::npos) {
        if (buffer.size() > MAX_LINE_LENGTH) {
            result.status = DecodeResult::Status::FormatError;
            result.error_message = "Line too long";
        } else {
            result.status = DecodeResult::Status::NeedMoreData;
        }
        return result;
    }

    std::string_view line = buffer.substr(0, line_end);
    std::size_t consumed = line_end + 2;

    if (line.size() > MAX_LINE_LENGTH - 2) {
        result.status = DecodeResult::Status::FormatError;
        result.error_message = "Line too long";
        result.consumed = consumed;
        return result;
    }

    result = parse_client_line(line);
    result.consumed = consumed;  // ← ВАЖНО: сохраняем consumed после parse_client_line
    return result;
}

DecodeResult Codec::parse_client_line(std::string_view line) {
    DecodeResult result;
    result.status = DecodeResult::Status::Ok;

    if (line.empty()) {
        result.status = DecodeResult::Status::FormatError;
        result.error_message = "Empty line";
        return result;
    }

    std::vector<std::string> tokens;
    std::string current;
    bool in_trailing = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        char c = line[i];

        if (in_trailing) {
            current += c;
        } else if (c == ' ') {
            if (!current.empty()) {
                tokens.push_back(current);
                current.clear();
            }
        } else if (c == ':' && current.empty() && i > 0) {
            in_trailing = true;
            current = std::string(line.substr(i + 1));
            break;
        } else {
            current += c;
        }
    }

    if (!current.empty()) {
        tokens.push_back(current);
    }

    if (tokens.empty()) {
        result.status = DecodeResult::Status::FormatError;
        result.error_message = "No command";
        return result;
    }

    std::string command = tokens[0];
    std::transform(command.begin(), command.end(), command.begin(), ::toupper);

    if (command == "NICK") {
        if (tokens.size() < 2) {
            result.status = DecodeResult::Status::FormatError;
            result.error_message = "NICK requires nickname";
            return result;
        }
        if (tokens[1].size() > MAX_NICK_LENGTH) {
            result.status = DecodeResult::Status::FormatError;
            result.error_message = "Nickname too long";
            return result;
        }
        result.command = NickCommand{tokens[1]};
    }
    else if (command == "USER") {
        if (tokens.size() < 5) {
            result.status = DecodeResult::Status::FormatError;
            result.error_message = "USER requires 4 parameters";
            return result;
        }
        result.command = UserCommand{tokens[1], tokens[4]};
    }
    else if (command == "JOIN") {
        if (tokens.size() < 2) {
            result.status = DecodeResult::Status::FormatError;
            result.error_message = "JOIN requires channel";
            return result;
        }
        result.command = JoinCommand{tokens[1]};
    }
    else if (command == "PART") {
        if (tokens.size() < 2) {
            result.status = DecodeResult::Status::FormatError;
            result.error_message = "PART requires channel";
            return result;
        }
        std::optional<std::string> reason;
        if (tokens.size() >= 3) reason = tokens[2];
        result.command = PartCommand{tokens[1], reason};
    }
    else if (command == "PRIVMSG") {
        if (tokens.size() < 3) {
            result.status = DecodeResult::Status::FormatError;
            result.error_message = "PRIVMSG requires target and text";
            return result;
        }
        result.command = PrivmsgCommand{tokens[1], tokens[2]};
    }
    else if (command == "QUIT") {
        std::optional<std::string> reason;
        if (tokens.size() >= 2) reason = tokens[1];
        result.command = QuitCommand{reason};
    }
    else if (command == "PING") {
        if (tokens.size() < 2) {
            result.status = DecodeResult::Status::FormatError;
            result.error_message = "PING requires token";
            return result;
        }
        result.command = PingCommand{tokens[1]};
    }
    else {
        std::vector<std::string> params(tokens.begin() + 1, tokens.end());
        result.command = UnknownCommand{command, params};
    }

    return result;
}

// ← ИСПРАВЛЕНИЕ: encode для конкретных типов ДОБАВЛЯЕТ \r\n
std::string Codec::encode(const NumericReply& reply) {
    std::ostringstream oss;
    oss << ":irc.chat.local " << std::setfill('0') << std::setw(3) << reply.code << " " << reply.target;
    for (const auto& param : reply.params) {
        oss << " " << param;
    }
    if (reply.trailing) {
        oss << " :" << *reply.trailing;
    }
    oss << "\r\n";  // ← ДОБАВЛЕНО
    return oss.str();
}

std::string Codec::encode(const MessageFromUser& msg) {
    std::ostringstream oss;
    oss << ":" << msg.nick << "!" << msg.user << "@" << msg.host << " " << msg.command;
    for (const auto& param : msg.params) {
        oss << " " << param;
    }
    if (msg.trailing) {
        oss << " :" << *msg.trailing;
    }
    oss << "\r\n";  // ← ДОБАВЛЕНО
    return oss.str();
}

std::string Codec::encode(const ServerReply& reply) {
    return format_server_line(reply);  // ← УБРАНО дублирование \r\n
}

std::string Codec::format_server_line(const ServerReply& reply) {
    return std::visit([](const auto& r) { return encode(r); }, reply);
}

} // namespace chat::protocol
