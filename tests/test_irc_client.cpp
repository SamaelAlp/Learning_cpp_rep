#include "irc_client.hpp"
#include "../protocol/codec.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include <boost/asio.hpp>

namespace asio = boost::asio;
using asio::ip::tcp;

using namespace chat::client;
using namespace chat::protocol;

namespace {

// ═══════════════════════════════════════════════════════════════
// Мок-сервер для тестов
// ═══════════════════════════════════════════════════════════════
class MockServer {
public:
    MockServer() : acceptor_(io_context_, tcp::endpoint(tcp::v4(), 0)) {
        port_ = acceptor_.local_endpoint().port();
    }

    uint16_t port() const { return port_; }

    void accept() {
        socket_ = tcp::socket(io_context_);
        acceptor_.accept(socket_);
    }

    std::string read_line() {
        std::string result;
        char c;
        boost::system::error_code ec;
        while (socket_.read_some(asio::buffer(&c, 1), ec) == 1) {
            if (c == '\n') {
                if (!result.empty() && result.back() == '\r') {
                    result.pop_back();
                }
                return result;
            }
            result += c;
        }
        return result;
    }

    void write_line(const std::string& line) {
        std::string data = line + "\r\n";
        boost::system::error_code ec;
        asio::write(socket_, asio::buffer(data), ec);
    }

    // Отправка данных по одному байту с паузой (ДЗ: медленный сервер)
    void write_slow(const std::string& data, std::chrono::milliseconds delay) {
        for (char c : data) {
            boost::system::error_code ec;
            asio::write(socket_, asio::buffer(&c, 1), ec);
            std::this_thread::sleep_for(delay);
        }
    }

    // Доступ к сокету для тестов
    tcp::socket& socket_for_test() { return socket_; }

    void close() {
        boost::system::error_code ec;
        socket_.close(ec);
    }

private:
    asio::io_context io_context_;
    tcp::acceptor acceptor_;
    tcp::socket socket_{io_context_};
    uint16_t port_;
};

} // namespace

// ═══════════════════════════════════════════════════════════════
// Базовые тесты
// ═══════════════════════════════════════════════════════════════

TEST(IrcClient, ConnectsToMockServer) {
    MockServer server;
    std::thread server_thread([&] {
        server.accept();
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        server.close();
    });

    IrcClient client;
    ASSERT_NO_THROW(client.connect("127.0.0.1", std::to_string(server.port())));
    EXPECT_TRUE(client.is_connected());

    std::this_thread::sleep_for(std::chrono::milliseconds{200});
    client.stop();
    server_thread.join();
}

TEST(IrcClient, SendsCommand) {
    MockServer server;
    std::string received;

    std::thread server_thread([&] {
        server.accept();
        received = server.read_line();
        server.close();
    });

    IrcClient client;
    client.connect("127.0.0.1", std::to_string(server.port()));
    client.send_command(NickCommand{"alice"});

    std::this_thread::sleep_for(std::chrono::milliseconds{100});
    client.stop();
    server_thread.join();

    EXPECT_EQ(received, "NICK alice");
}

// ═══════════════════════════════════════════════════════════════
// Тест на получение сообщений
// ═══════════════════════════════════════════════════════════════
//
// КЛЮЧЕВОЙ МОМЕНТ: handler устанавливается ДО connect(),
// чтобы избежать race condition с read_loop.
TEST(IrcClient, ReceivesMessages) {
    MockServer server;
    std::vector<ServerReply> received;

    std::thread server_thread([&] {
        server.accept();
        server.write_line(":irc.test 001 alice :Welcome to the network");
        server.write_line(":bob!bob@host PRIVMSG #general :Hello!");
        std::this_thread::sleep_for(std::chrono::milliseconds{500});
        server.close();
    });

    IrcClient client;
    // Устанавливаем handler ДО подключения, чтобы не пропустить сообщения
    client.set_message_handler([&](const ServerReply& reply) {
        received.push_back(reply);
    });
    client.connect("127.0.0.1", std::to_string(server.port()));

    // Даём время на приём всех сообщений
    std::this_thread::sleep_for(std::chrono::milliseconds{1000});
    client.stop();
    server_thread.join();

    ASSERT_EQ(received.size(), 2u);
    ASSERT_TRUE(std::holds_alternative<NumericReply>(received[0]));
    EXPECT_EQ(std::get<NumericReply>(received[0]).code, 1);

    ASSERT_TRUE(std::holds_alternative<MessageFromUser>(received[1]));
    auto& msg = std::get<MessageFromUser>(received[1]);
    EXPECT_EQ(msg.nick, "bob");
    EXPECT_EQ(msg.command, "PRIVMSG");
}

// ═══════════════════════════════════════════════════════════════
// Тест на частичные чтения (ответ приходит несколькими порциями)
// ═══════════════════════════════════════════════════════════════
TEST(IrcClient, HandlesPartialReads) {
    MockServer server;
    std::vector<ServerReply> received;

    std::thread server_thread([&] {
        server.accept();
        // Отправляем сообщение по частям с паузами
        server.write_slow(":irc.test 001 alice :Welcome\r\n",
                         std::chrono::milliseconds{20});
        std::this_thread::sleep_for(std::chrono::milliseconds{500});
        server.close();
    });

    IrcClient client;
    client.set_message_handler([&](const ServerReply& reply) {
        received.push_back(reply);
    });
    client.connect("127.0.0.1", std::to_string(server.port()));

    // Даём время на приём всех байтов и сборку сообщения
    std::this_thread::sleep_for(std::chrono::milliseconds{1500});
    client.stop();
    server_thread.join();

    // Несмотря на то, что сообщение приходило по частям, клиент
    // собрал его корректно благодаря буферу накопления.
    ASSERT_EQ(received.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<NumericReply>(received[0]));
}

// ═══════════════════════════════════════════════════════════════
// ДЗ: медленный сервер (отдаёт по одному байту)
// ═══════════════════════════════════════════════════════════════
TEST(IrcClient, SlowServerOneByteAtATime) {
    MockServer server;
    std::vector<ServerReply> received;

    std::thread server_thread([&] {
        server.accept();
        // Отправляем по одному байту с большой паузой
        std::string msg = ":irc.test 353 alice = #general :alice bob\r\n";
        for (char c : msg) {
            boost::system::error_code ec;
            asio::write(server.socket_for_test(), asio::buffer(&c, 1), ec);
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{500});
        server.close();
    });

    IrcClient client;
    client.set_message_handler([&](const ServerReply& reply) {
        received.push_back(reply);
    });
    client.connect("127.0.0.1", std::to_string(server.port()));

    // Даём время на приём всех байтов (30 мс × длину сообщения + запас)
    std::this_thread::sleep_for(std::chrono::milliseconds{3000});
    client.stop();
    server_thread.join();

    // Клиент собрал сообщение правильно, несмотря на то, что оно
    // приходило по одному байту с паузами.
    ASSERT_EQ(received.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<NumericReply>(received[0]));
    EXPECT_EQ(std::get<NumericReply>(received[0]).code, 353);
}

// ═══════════════════════════════════════════════════════════════
// ДЗ: сервер обрывает соединение на середине строки
// ═══════════════════════════════════════════════════════════════
TEST(IrcClient, ServerDisconnectsMidMessage) {
    MockServer server;
    std::vector<std::string> errors;

    std::thread server_thread([&] {
        server.accept();
        // Отправляем неполное сообщение (без \r\n) и закрываем
        boost::system::error_code ec;
        asio::write(server.socket_for_test(),
                   asio::buffer(":irc.test 001 alice :Welco"), ec);
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
        server.close();  // Обрыв на середине
    });

    IrcClient client;
    client.set_error_handler([&](const std::string& err) {
        errors.push_back(err);
    });
    client.connect("127.0.0.1", std::to_string(server.port()));

    std::this_thread::sleep_for(std::chrono::milliseconds{500});
    client.stop();
    server_thread.join();

    // Клиент обнаружил обрыв и сообщил об ошибке, а не завис.
    EXPECT_FALSE(errors.empty());
    EXPECT_FALSE(client.is_connected());
}

// ═══════════════════════════════════════════════════════════════
// Тест таймаута подключения
// ═══════════════════════════════════════════════════════════════
TEST(IrcClient, ConnectTimeout) {
    // Подключаемся к заведомо недоступному адресу (TEST-NET-1, RFC 5737).
    // Таймаут должен сработать за 1 секунду, а не висеть вечно.
    IrcClient client;

    auto start = std::chrono::steady_clock::now();
    EXPECT_THROW(
        client.connect("192.0.2.1", "9999", std::chrono::seconds{1}),
        std::runtime_error
    );
    auto elapsed = std::chrono::steady_clock::now() - start;

    // Таймаут должен быть близок к 1 секунде (с запасом).
    EXPECT_LT(elapsed, std::chrono::seconds{3});
}

// ═══════════════════════════════════════════════════════════════
// Тест на несуществующий хост
// ═══════════════════════════════════════════════════════════════
TEST(IrcClient, ConnectToUnreachableHost) {
    IrcClient client;
    EXPECT_THROW(
        client.connect("this-host-definitely-does-not-exist.invalid", "9999"),
        std::exception
    );
}