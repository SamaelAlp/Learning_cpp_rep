#include "codec.hpp"

#include <gtest/gtest.h>

#include <random>
#include <string>

using namespace chat::protocol;

// ═══════════════════════════════════════════════════════════════
// Тесты roundtrip (Этап 13, критерий готовности)
// ═══════════════════════════════════════════════════════════════

TEST(Codec, RoundtripNumericReply) {
    NumericReply reply{001, "alice", {}, "Welcome to the chat network, alice!"};
    std::string encoded = Codec::encode(reply);
    EXPECT_EQ(encoded, ":irc.chat.local 001 alice :Welcome to the chat network, alice!\r\n");
}

TEST(Codec, RoundtripMessageFromUser) {
    MessageFromUser msg{"bob", "bob", "localhost", "PRIVMSG", {"#general"}, "Hello, world!"};
    std::string encoded = Codec::encode(msg);
    EXPECT_EQ(encoded, ":bob!bob@localhost PRIVMSG #general :Hello, world!\r\n");
}

// ═══════════════════════════════════════════════════════════════
// Тесты декодирования команд клиента
// ═══════════════════════════════════════════════════════════════

TEST(Codec, DecodeNickCommand) {
    std::string buffer = "NICK alice\r\n"; // <-- Убедитесь, что \r\n есть
    auto result = Codec::decode(buffer);
    ASSERT_EQ(result.status, DecodeResult::Status::Ok);
    ASSERT_TRUE(result.command.has_value());
    ASSERT_TRUE(std::holds_alternative<NickCommand>(*result.command));
    EXPECT_EQ(std::get<NickCommand>(*result.command).nickname, "alice");
    EXPECT_EQ(result.consumed, buffer.size()); // Теперь будет 12, а не 0
}

TEST(Codec, DecodeJoinCommand) {
    std::string buffer = "JOIN #general\r\n";
    auto result = Codec::decode(buffer);
    ASSERT_EQ(result.status, DecodeResult::Status::Ok);
    ASSERT_TRUE(result.command.has_value());
    ASSERT_TRUE(std::holds_alternative<JoinCommand>(*result.command));
    EXPECT_EQ(std::get<JoinCommand>(*result.command).channel, "#general");
}

TEST(Codec, DecodePrivmsgCommand) {
    std::string buffer = "PRIVMSG #general :Hello, world!\r\n";
    auto result = Codec::decode(buffer);
    ASSERT_EQ(result.status, DecodeResult::Status::Ok);
    ASSERT_TRUE(result.command.has_value());
    ASSERT_TRUE(std::holds_alternative<PrivmsgCommand>(*result.command));
    auto& cmd = std::get<PrivmsgCommand>(*result.command);
    EXPECT_EQ(cmd.target, "#general");
    EXPECT_EQ(cmd.text, "Hello, world!");
}

TEST(Codec, DecodeUnknownCommand) {
    std::string buffer = "FOOBAR baz qux\r\n";
    auto result = Codec::decode(buffer);
    ASSERT_EQ(result.status, DecodeResult::Status::Ok);
    ASSERT_TRUE(result.command.has_value());
    ASSERT_TRUE(std::holds_alternative<UnknownCommand>(*result.command));
    auto& cmd = std::get<UnknownCommand>(*result.command);
    EXPECT_EQ(cmd.command, "FOOBAR");
    EXPECT_EQ(cmd.params.size(), 2);
}

// ═══════════════════════════════════════════════════════════════
// Тесты на неполные данные (Этап 13, п.4)
// ═══════════════════════════════════════════════════════════════

TEST(Codec, DecodeNeedMoreData) {
    std::string buffer = "NICK ali";  // нет \r\n
    auto result = Codec::decode(buffer);
    EXPECT_EQ(result.status, DecodeResult::Status::NeedMoreData);
    EXPECT_EQ(result.consumed, 0);
}

TEST(Codec, DecodeEmptyBuffer) {
    std::string buffer = "";
    auto result = Codec::decode(buffer);
    EXPECT_EQ(result.status, DecodeResult::Status::NeedMoreData);
}

// ═══════════════════════════════════════════════════════════════
// Тесты на ошибки формата
// ═══════════════════════════════════════════════════════════════

TEST(Codec, DecodeLineTooLong) {
    std::string buffer(600, 'A');
    buffer += "\r\n";
    auto result = Codec::decode(buffer);
    EXPECT_EQ(result.status, DecodeResult::Status::FormatError);
    EXPECT_EQ(result.error_message, "Line too long");
}

TEST(Codec, DecodeEmptyLine) {
    std::string buffer = "\r\n";
    auto result = Codec::decode(buffer);
    EXPECT_EQ(result.status, DecodeResult::Status::FormatError);
    EXPECT_EQ(result.error_message, "Empty line");
}

TEST(Codec, DecodeNickTooLong) {
    std::string buffer = "NICK verylongnickname\r\n";
    auto result = Codec::decode(buffer);
    EXPECT_EQ(result.status, DecodeResult::Status::FormatError);
    EXPECT_EQ(result.error_message, "Nickname too long");
}

// ═══════════════════════════════════════════════════════════════
// Тесты на произвольную нарезку (Этап 13, п.5)
// ═══════════════════════════════════════════════════════════════

TEST(Codec, DecodeArbitrarySlicing) {
    std::string full_message = "PRIVMSG #general :Hello, world!\r\n";

    // Подаём побайтно
    for (std::size_t chunk_size = 1; chunk_size <= full_message.size(); ++chunk_size) {
        std::string buffer;
        DecodeResult final_result;
        bool done = false;

        for (std::size_t i = 0; i < full_message.size() && !done; i += chunk_size) {
            buffer += full_message.substr(i, chunk_size);
            auto result = Codec::decode(buffer);

            if (result.status == DecodeResult::Status::Ok) {
                final_result = result;
                done = true;
            } else if (result.status == DecodeResult::Status::FormatError) {
                final_result = result;
                done = true;
            }
            // NeedMoreData — продолжаем добавлять данные
        }

        ASSERT_TRUE(done) << "Failed with chunk_size=" << chunk_size;
        ASSERT_EQ(final_result.status, DecodeResult::Status::Ok);
        ASSERT_TRUE(final_result.command.has_value());
        ASSERT_TRUE(std::holds_alternative<PrivmsgCommand>(*final_result.command));
    }
}

TEST(Codec, DecodeMultipleMessages) {
    std::string buffer = "NICK alice\r\nJOIN #general\r\nPRIVMSG #general :Hi\r\n";

    auto result1 = Codec::decode(buffer);
    ASSERT_EQ(result1.status, DecodeResult::Status::Ok);
    ASSERT_TRUE(std::holds_alternative<NickCommand>(*result1.command));
    buffer = buffer.substr(result1.consumed);

    auto result2 = Codec::decode(buffer);
    ASSERT_EQ(result2.status, DecodeResult::Status::Ok);
    ASSERT_TRUE(std::holds_alternative<JoinCommand>(*result2.command));
    buffer = buffer.substr(result2.consumed);

    auto result3 = Codec::decode(buffer);
    ASSERT_EQ(result3.status, DecodeResult::Status::Ok);
    ASSERT_TRUE(std::holds_alternative<PrivmsgCommand>(*result3.command));
}

TEST(Codec, DecodeRandomSlicing) {
    std::string full_message = "PRIVMSG #general :Hello, world!\r\n";
    std::mt19937 rng(42);

    for (int iter = 0; iter < 100; ++iter) {
        std::string buffer;
        std::size_t pos = 0;
        DecodeResult final_result;
        bool done = false;

        while (pos < full_message.size() && !done) {
            std::uniform_int_distribution<std::size_t> dist(1, 5);
            std::size_t chunk_size = dist(rng);
            buffer += full_message.substr(pos, chunk_size);
            pos += chunk_size;

            auto result = Codec::decode(buffer);

            if (result.status == DecodeResult::Status::Ok) {
                final_result = result;
                done = true;
            } else if (result.status == DecodeResult::Status::FormatError) {
                final_result = result;
                done = true;
            }
        }

        ASSERT_TRUE(done);
        ASSERT_EQ(final_result.status, DecodeResult::Status::Ok);
    }
}

// ═══════════════════════════════════════════════════════════════
// Тесты на склейку сообщений (Этап 13, п.5)
// ═══════════════════════════════════════════════════════════════

TEST(Codec, DecodeConcatenatedMessages) {
    // Несколько сообщений в одном буфере — типичная ситуация при активной переписке
    std::string buffer = "NICK alice\r\nUSER alice 0 * :Alice\r\nJOIN #general\r\n";

    int message_count = 0;
    while (!buffer.empty()) {
        auto result = Codec::decode(buffer);
        if (result.status == DecodeResult::Status::Ok) {
            ++message_count;
            buffer = buffer.substr(result.consumed);
        } else {
            break;
        }
    }

    EXPECT_EQ(message_count, 3);
}