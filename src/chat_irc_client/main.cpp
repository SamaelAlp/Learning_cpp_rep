#include "../protocol/codec.hpp"
#include "../protocol/message.hpp"

#include <boost/asio.hpp>
#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <stop_token>

namespace asio = boost::asio;
using asio::ip::tcp;

std::mutex g_console_mutex;
std::atomic<bool> g_running{true};

void print(const std::string& msg) {
    std::lock_guard<std::mutex> lock(g_console_mutex);
    std::cout << msg << "\n" << std::flush;
}

// Поток приёма сообщений от сервера
void read_loop(tcp::socket& socket, std::stop_token stop) {
    std::string buffer;
    std::array<char, 4096> read_buf;

    while (!stop.stop_requested() && socket.is_open()) {
        boost::system::error_code ec;
        auto bytes = socket.read_some(asio::buffer(read_buf), ec);

        if (ec) {
            if (ec != asio::error::eof && ec != asio::error::operation_aborted) {
                print("[read error: " + ec.message() + "]");
            }
            break;
        }

        buffer.append(read_buf.data(), bytes);

        // Извлекаем все полные сообщения
        while (true) {
            // Ищем \r\n
            auto pos = buffer.find("\r\n");
            if (pos == std::string::npos) break;

            std::string line = buffer.substr(0, pos);
            buffer.erase(0, pos + 2);

            if (line.empty()) continue;

            // Отвечаем на PING от сервера
            if (line.rfind("PING", 0) == 0) {
                std::string pong = "PONG" + line.substr(4) + "\r\n";
                boost::system::error_code wec;
                asio::write(socket, asio::buffer(pong), wec);
                print("[sent " + pong.substr(0, pong.size()-2) + "]");
                continue;
            }

            // Пытаемся разобрать как ServerReply через Codec
            std::string full_line = line + "\r\n";
            auto result = chat::protocol::Codec::decode(full_line);
            if (result.status == chat::protocol::DecodeResult::Status::Ok &&
                result.reply.has_value()) {
                // Форматируем для вывода
                std::visit([](const auto& r) {
                    using T = std::decay_t<decltype(r)>;
                    if constexpr (std::is_same_v<T, chat::protocol::NumericReply>) {
                        std::lock_guard<std::mutex> lock(g_console_mutex);
                        std::cout << "[" << r.code << "] ";
                        for (const auto& p : r.params) std::cout << p << " ";
                        if (r.trailing) std::cout << ": " << *r.trailing;
                        std::cout << "\n" << std::flush;
                    } else {
                        std::lock_guard<std::mutex> lock(g_console_mutex);
                        std::cout << "<" << r.nick << "> ";
                        if (r.trailing) std::cout << *r.trailing;
                        else for (const auto& p : r.params) std::cout << p << " ";
                        std::cout << "\n" << std::flush;
                    }
                }, *result.reply);
            } else {
                // Не удалось разобрать — выводим как есть
                print("<< " + line);
            }
        }
    }
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <host> <port> [nick]\n";
        return 1;
    }

    std::string host = argv[1];
    std::string port = argv[2];
    std::string nick = argc >= 4 ? argv[3] : "guest";

    try {
        asio::io_context io;
        tcp::resolver resolver(io);
        tcp::socket socket(io);

        print("Connecting to " + host + ":" + port + "...");

        // Разрешаем имя и подключаемся
        auto endpoints = resolver.resolve(host, port);
        asio::connect(socket, endpoints);

        print("Connected! Nick: " + nick);

        // Регистрируемся на сервере
        auto send_line = [&](const std::string& line) {
            std::string data = line + "\r\n";
            boost::system::error_code ec;
            asio::write(socket, asio::buffer(data), ec);
            if (ec) {
                print("[send error: " + ec.message() + "]");
            } else {
                print(">> " + line);
            }
        };

        // Отправляем NICK и USER для регистрации
        send_line("NICK " + nick);
        send_line("USER " + nick + " 0 * :" + nick);

        // Запускаем поток приёма
        std::jthread reader([&](std::stop_token stop) {
            read_loop(socket, stop);
        });

        // Главный цикл: читаем stdin и отправляем команды
        std::string line;
        print("Type IRC commands. Type /quit to exit.");
        while (g_running && std::getline(std::cin, line)) {
            if (line.empty()) continue;

            if (line == "/quit" || line == "/quit ") {
                send_line("QUIT :Goodbye");
                g_running = false;
                break;
            }

            // Отправляем команду как есть (без префикса /)
            if (line[0] == '/') line = line.substr(1);
            send_line(line);
        }

        // Останавливаем
        g_running = false;
        reader.request_stop();
        socket.close();

        print("Disconnected.");
        return 0;
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 2;
    }
}