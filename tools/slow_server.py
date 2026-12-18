#!/usr/bin/env python3
"""Медленный IRC-сервер для тестирования клиента (ДЗ Этапа 14)."""
import socket
import time
import sys

def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "slow"

    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 6667))
        s.listen(1)
        print(f"Listening on 127.0.0.1:6667 (mode={mode})")

        conn, addr = s.accept()
        print(f"Connected by {addr}")

        if mode == "slow":
            # Отправляем по одному байту с паузой
            msg = ":irc.test 001 alice :Welcome to the network\r\n"
            for c in msg:
                conn.send(c.encode())
                time.sleep(0.1)
            print("Slow send complete")

        elif mode == "truncate":
            # Обрыв на середине сообщения
            msg = ":irc.test 001 alice :Welco"  # без \r\n
            conn.send(msg.encode())
            time.sleep(0.5)
            conn.close()
            print("Truncated send, connection closed")

        conn.close()

if __name__ == "__main__":
    main()

# # Медленный сервер
# python3 tools/slow_server.py slow

# # Обрыв соединения
# python3 tools/slow_server.py truncate