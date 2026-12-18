#include "irc_client.hpp"

#include <iostream>
#include <sstream>

namespace chat::client {

IrcClient::IrcClient()
    : socket_(io_context_)
    , resolver_(io_context_)
{}

IrcClient::~IrcClient() {
    stop();
}

// ═══════════════════════════════════════════════════════════════
// Подключение через async_connect + timer (правильный паттерн)
// ═══════════════════════════════════════════════════════════════
void IrcClient::connect(std::string_view host,
                        std::string_view port,
                        std::chrono::seconds timeout) {
    auto endpoints = resolver_.resolve(tcp::v4(), std::string(host), std::string(port));

    boost::system::error_code connect_ec;
    asio::steady_timer timer(io_context_);
    
    timer.expires_after(timeout);
    timer.async_wait([&](const boost::system::error_code& ec) {
        if (!ec) {
            boost::system::error_code close_ec;
            socket_.close(close_ec);
            connect_ec = asio::error::timed_out;
            io_context_.stop();
        }
    });

    asio::async_connect(socket_, endpoints,
        [&](const boost::system::error_code& ec, const tcp::endpoint&) {
            connect_ec = ec;
            timer.cancel();
            io_context_.stop();
        });

    io_context_.run();

    if (connect_ec == asio::error::timed_out || 
        connect_ec == asio::error::operation_aborted) {
        throw std::runtime_error("Connection timeout");
    }
    if (connect_ec) {
        throw boost::system::system_error(connect_ec);
    }

    // Перезапускаем io_context для будущих операций
    io_context_.restart();

    connected_ = true;

    // Запускаем поток приёма
    read_thread_ = std::jthread([this](std::stop_token stop) {
        read_loop(stop);
    });
}

void IrcClient::send_command(const protocol::ClientCommand& cmd) {
    std::string line;

    std::visit([&](const auto& c) {
        using T = std::decay_t<decltype(c)>;
        if constexpr (std::is_same_v<T, protocol::NickCommand>) {
            line = "NICK " + c.nickname;
        } else if constexpr (std::is_same_v<T, protocol::UserCommand>) {
            line = "USER " + c.username + " 0 * :" + c.realname;
        } else if constexpr (std::is_same_v<T, protocol::JoinCommand>) {
            line = "JOIN " + c.channel;
        } else if constexpr (std::is_same_v<T, protocol::PartCommand>) {
            line = "PART " + c.channel;
            if (c.reason) line += " :" + *c.reason;
        } else if constexpr (std::is_same_v<T, protocol::PrivmsgCommand>) {
            line = "PRIVMSG " + c.target + " :" + c.text;
        } else if constexpr (std::is_same_v<T, protocol::QuitCommand>) {
            line = "QUIT";
            if (c.reason) line += " :" + *c.reason;
        } else if constexpr (std::is_same_v<T, protocol::PingCommand>) {
            line = "PING :" + c.token;
        } else if constexpr (std::is_same_v<T, protocol::UnknownCommand>) {
            line = c.command;
            for (const auto& p : c.params) line += " " + p;
        }
    }, cmd);

    send_raw(line);
}

void IrcClient::send_raw(std::string_view line) {
    if (!connected_ || stopped_) return;

    std::string data(line);
    data += "\r\n";

    try {
        boost::system::error_code ec;
        asio::write(socket_, asio::buffer(data), ec);

        if (ec) {
            connected_ = false;
            if (error_handler_) error_handler_(ec.message());
        }
    } catch (const boost::system::system_error& e) {
        connected_ = false;
        if (error_handler_) error_handler_(e.what());
    } catch (const std::exception& e) {
        connected_ = false;
        if (error_handler_) error_handler_(e.what());
    }
}

void IrcClient::read_loop(std::stop_token stop) {
    try {
        while (!stop.stop_requested() && connected_) {
            boost::system::error_code ec;

            auto bytes_read = socket_.read_some(asio::buffer(read_buffer_), ec);

            if (ec) {
                if (ec == asio::error::eof ||
                    ec == asio::error::connection_reset ||
                    ec == asio::error::connection_aborted) {
                    if (!receive_buffer_.empty()) {
                        std::string err = "Connection closed with incomplete message: "
                                        + receive_buffer_;
                        if (error_handler_) error_handler_(err);
                    }
                    connected_ = false;
                    break;
                }
                if (stop.stop_requested()) break;

                connected_ = false;
                if (error_handler_) error_handler_(ec.message());
                break;
            }

            receive_buffer_.append(read_buffer_.data(), bytes_read);

            while (!receive_buffer_.empty()) {
                auto result = protocol::Codec::decode(receive_buffer_);

                if (result.status == protocol::DecodeResult::Status::Ok) {
                    if (result.reply.has_value()) {
                        handle_message(*result.reply);
                    }
                    receive_buffer_.erase(0, result.consumed);
                }
                else if (result.status == protocol::DecodeResult::Status::NeedMoreData) {
                    break;
                }
                else {
                    if (error_handler_) error_handler_(result.error_message);
                    receive_buffer_.erase(0, result.consumed > 0 ? result.consumed : 1);
                }
            }
        }
    }
    catch (const boost::system::system_error& e) {
        if (!stop.stop_requested() && error_handler_) {
            error_handler_(e.what());
        }
        connected_ = false;
    }
    catch (const std::exception& e) {
        if (!stop.stop_requested() && error_handler_) {
            error_handler_(e.what());
        }
        connected_ = false;
    }
}

void IrcClient::handle_message(const protocol::ServerReply& reply) {
    std::lock_guard<std::mutex> lock(handler_mutex_);
    if (message_handler_) {
        message_handler_(reply);
    } else {
        pending_messages_.push_back(reply);
    }
}

void IrcClient::set_message_handler(MessageHandler handler) {
    std::lock_guard<std::mutex> lock(handler_mutex_);
    message_handler_ = std::move(handler);
    if (message_handler_) {
        for (const auto& msg : pending_messages_) {
            message_handler_(msg);
        }
        pending_messages_.clear();
    }
}

void IrcClient::set_error_handler(ErrorHandler handler) {
    error_handler_ = std::move(handler);
}

void IrcClient::print_line(const std::string& line) {
    std::lock_guard<std::mutex> lock(console_mutex_);
    std::cout << line << '\n' << std::flush;
}

std::string IrcClient::format_reply(const protocol::ServerReply& reply) {
    return std::visit([](const auto& r) -> std::string {
        using T = std::decay_t<decltype(r)>;
        if constexpr (std::is_same_v<T, protocol::NumericReply>) {
            std::ostringstream oss;
            oss << "[" << r.code << "] " << r.target;  // ← добавили target
            for (const auto& p : r.params) {
                oss << " " << p;
            }
            if (r.trailing) {
                oss << " :" << *r.trailing;  // ← убрали пробел перед ':'
            }
            return oss.str();
        } else {
            // MessageFromUser
            std::ostringstream oss;
            oss << "<" << r.nick << "> " << r.command;
            for (const auto& p : r.params) {
                oss << " " << p;
            }
            if (r.trailing) {
                oss << " :" << *r.trailing;
            }
            return oss.str();
        }
    }, reply);
}

void IrcClient::run() {
    std::string line;
    while (connected_ && !stopped_ && std::getline(std::cin, line)) {
        if (line.empty()) continue;
        if (line == "/quit") {
            send_raw("QUIT :Goodbye");
            break;
        }

        std::string buffer = line + "\r\n";
        auto result = protocol::Codec::decode(buffer);

        if (result.status == protocol::DecodeResult::Status::Ok &&
            result.command.has_value()) {
            send_command(*result.command);
        } else {
            send_raw(line);
        }
    }

    stop();
}

void IrcClient::stop() {
    if (stopped_.exchange(true)) return;
    connected_ = false;

    boost::system::error_code ec;
    socket_.shutdown(tcp::socket::shutdown_both, ec);
    socket_.close(ec);

    if (read_thread_.joinable()) {
        read_thread_.request_stop();
        read_thread_.join();
    }
}

} // namespace chat::client
