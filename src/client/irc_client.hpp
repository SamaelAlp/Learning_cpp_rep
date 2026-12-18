#pragma once

#include "../protocol/codec.hpp"
#include "../protocol/message.hpp"

#include <boost/asio.hpp>
#include <functional>
#include <mutex>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace chat::client {

namespace asio = boost::asio;
using asio::ip::tcp;

class IrcClient {
public:
    IrcClient();
    ~IrcClient();

    IrcClient(const IrcClient&) = delete;
    IrcClient& operator=(const IrcClient&) = delete;

    void connect(std::string_view host,
                 std::string_view port,
                 std::chrono::seconds timeout = std::chrono::seconds{5});

    void send_command(const protocol::ClientCommand& cmd);
    void send_raw(std::string_view line);
    void run();
    void stop();

    using MessageHandler = std::function<void(const protocol::ServerReply&)>;
    void set_message_handler(MessageHandler handler);

    using ErrorHandler = std::function<void(const std::string&)>;
    void set_error_handler(ErrorHandler handler);

    [[nodiscard]] const std::string& receive_buffer() const noexcept {
        return receive_buffer_;
    }

    [[nodiscard]] bool is_connected() const noexcept { return connected_; }

private:
    asio::io_context io_context_;
    tcp::socket socket_;
    tcp::resolver resolver_;

    std::string receive_buffer_;
    std::array<char, 4096> read_buffer_;

    std::jthread read_thread_;
    std::mutex console_mutex_;

    // Защита от race condition между read_loop и set_message_handler
    std::mutex handler_mutex_;
    MessageHandler message_handler_;
    std::vector<protocol::ServerReply> pending_messages_;

    ErrorHandler error_handler_;

    std::atomic<bool> connected_{false};
    std::atomic<bool> stopped_{false};

    void read_loop(std::stop_token stop);
    void handle_message(const protocol::ServerReply& reply);
    void print_line(const std::string& line);
    static std::string format_reply(const protocol::ServerReply& reply);
};

} // namespace chat::client