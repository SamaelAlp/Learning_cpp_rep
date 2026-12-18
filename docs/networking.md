# Соответствие Boost.Asio и системных вызовов POSIX (Этап 14)

## Таблица соответствий

| Вызов Asio | Системный вызов POSIX | Что делает Asio дополнительно |
|------------|----------------------|-------------------------------|
| `tcp::resolver::resolve()` | `getaddrinfo()` | RAII-обёртка над `addrinfo`, автоматическое освобождение через `freeaddrinfo()`, поддержка async-версии через `io_context`, интеграция с `error_code` вместо `errno` |
| `tcp::socket::connect()` | `socket()` + `connect()` | Asio создаёт сокет (`socket(AF_INET, SOCK_STREAM, 0)`) автоматически, устанавливает `O_NONBLOCK` для async-режима, интегрирует с `io_context` через epoll/kqueue |
| `tcp::socket::close()` | `close()` | Asio вызывает `shutdown(SHUT_RDWR)` перед `close()` для корректного завершения TCP-сессии, освобождает ресурсы в `io_context` |
| `asio::write()` | Цикл `send()` / `write()` | **Важно**: `write()` — это не один системный вызов. Это цикл поверх `send()`, который гарантирует отправку всех байт, даже если один `send()` отправил только часть (частичная запись). POSIX `write()` тоже может вернуть меньше, чем запрошено |
| `tcp::socket::read_some()` | `recv()` | Asio оборачивает `recv()` в безопасный интерфейс, интегрирует с `io_context`, поддерживает async-версию. Возвращает число реально прочитанных байт (может быть меньше размера буфера) |

## Проверка через strace

```bash
# Запустить клиента под strace
strace -e trace=network,write,read -f ./build/chat_client irc.libera.chat 6667

# Ожидаемые вызовы:
# socket(AF_INET, SOCK_STREAM, IPPROTO_IP) = 3
# connect(3, {sa_family=AF_INET, sin_port=htons(6667), ...}) = 0
# sendto(3, "NICK alice\r\n", ...) = 12
# recvfrom(3, ":irc...", ...) = 256
# close(3) = 0

Почему Asio, а не голые системные вызовы?
Портативность: Asio работает на Linux (epoll), macOS (kqueue), Windows (IOCP) без изменения кода
Безопасность: RAII-обёртки предотвращают утечки дескрипторов
Async-режим: возможность писать неблокирующий код без ручного управления select()/poll()
Обработка ошибок: error_code вместо глобального errno
Интеграция с io_context: единый цикл событий для сокетов, таймеров, сигналов
Цена: сложность абстракции, необходимость понимать, что под капотом всё равно системные вызовы.

Что видно в strace
При запуске клиента под strace видно последовательность:
socket(AF_INET, SOCK_STREAM, IPPROTO_TCP) = 3
connect(3, {sa_family=AF_INET, sin_port=htons(6667), sin_addr=...}) = 0
sendto(3, "NICK alice\r\n", 12, MSG_NOSIGNAL, NULL, 0) = 12
recvfrom(3, ":irc.chat.local 001 alice :Welco"..., 4096, 0, NULL, NULL) = 150
sendto(3, "USER alice 0 * :Alice\r\n", 23, MSG_NOSIGNAL, NULL, 0) = 23
...
close(3) = 0

Каждому Asio-вызову соответствует один или несколько системных вызовов.


## Проверка на реальном IRC-сервере

Тестировалось с Ergo IRC-сервером в Docker:

```bash
docker run -it --name lab-ircd -p 6667:6667 ergochat/ergo:latest
./build/chat_irc_client 127.0.0.1 6667 alice