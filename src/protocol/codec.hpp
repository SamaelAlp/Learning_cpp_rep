#pragma once

#include "message.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace chat::protocol {

// ═══════════════════════════════════════════════════════════════
// Результат декодирования (Этап 13, п.4)
// ═══════════════════════════════════════════════════════════════
//
// Декодер возвращает одно из трёх состояний:
//   1. Ok          — сообщение разобрано, consumed байт потреблено
//   2. NeedMore    — данных недостаточно, ждите ещё
//   3. FormatError — ошибка формата (слишком длинная строка, неверный синтаксис)
//
// Третье состояние критично: без него невозможно отличить
// "данных ещё нет" от "данные некорректны". В студенческих
// реализациях часто бросают исключение при неполных данных —
// это неправильно, т.к. неполные данные — штатная ситуация
// при работе с TCP-потоком.
struct DecodeResult {
    enum class Status {
        Ok,
        NeedMoreData,
        FormatError
    };

    Status status;
    std::size_t consumed = 0;  // сколько байт потреблено из буфера
    std::optional<ClientCommand> command;
    std::optional<ServerReply> reply;
    std::string error_message;  // для FormatError
};

// ═══════════════════════════════════════════════════════════════
// Кодек протокола
// ═══════════════════════════════════════════════════════════════
class Codec {
public:
    // ─── Кодирование (Этап 13, п.3) ──────────────────────────
    // Превращает ответ сервера в последовательность байт.
    // Работает с буфером, не с сетью.
    static std::string encode(const ServerReply& reply);
    static std::string encode(const NumericReply& reply);
    static std::string encode(const MessageFromUser& msg);

    // ─── Декодирование (Этап 13, п.4) ────────────────────────
    // Принимает буфер и возвращает результат разбора.
    // НЕ бросает исключение при неполных данных — это штатная ситуация.
    static DecodeResult decode(std::string_view buffer);

    // ─── Вспомогательные функции ─────────────────────────────
    // Найти позицию \r\n в буфере. Возвращает npos, если не найдено.
    static std::size_t find_line_end(std::string_view buffer);

    // Разобрать одну строку (без \r\n) в команду клиента.
    static DecodeResult parse_client_line(std::string_view line);

    // Собрать строку ответа сервера (без \r\n).
    static std::string format_server_line(const ServerReply& reply);

private:
    static DecodeResult parse_server_line(std::string_view line);
    
};

} // namespace chat::protocol