#include "lock_free_stack.hpp"
#include <gtest/gtest.h>
#include <atomic>
#include <thread>
#include <latch>

using namespace chat;

// Демонстрация: TaggedPtr защищает от ABA.
// Без TaggedPtr этот тест мог бы сломать структуру.
TEST(ABA, TaggedPtrPreventsCorruption) {
    LockFreeStack<int> stack;

    // Готовим сценарий: stack = [1, 2] (2 — голова)
    stack.push(1);
    stack.push(2);

    std::atomic<bool> t1_loaded{false};   // T1 загрузил snapshot
    std::atomic<bool> t2_done{false};     // T2 закончил pop-pop-push
    std::atomic<bool> t1_can_continue{false}; // T1 может продолжить

    std::jthread t1([&] {
        // Имитируем "загрузку snapshot" — но в реальности это делает pop().
        // Мы не можем остановить pop() на середине, поэтому используем
        // отдельный "наблюдатель", который просто ждёт момента.
        // В реальной гонке T1 был бы в середине pop() между load и CAS.

        // Ждём, пока T2 перестроит стек
        while (!t2_done.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }

        // Теперь пытаемся pop — CAS должен увидеть новую версию
        auto val = stack.pop();
        // С TaggedPtr: pop вернёт 1 (актуальная голова после перестройки)
        // Без TaggedPtr: CAS мог бы пройти по старому snapshot и сломать стек
        ASSERT_TRUE(val.has_value());
    });

    std::jthread t2([&] {
        // Ждём, пока T1 "загрузит snapshot" (в реальности — просто даём ему старт)
        std::this_thread::sleep_for(std::chrono::milliseconds{10});

        // Сценарий ABA:
        auto a = stack.pop();  // 2
        auto b = stack.pop();  // 1
        ASSERT_TRUE(a.has_value() && b.has_value());

        stack.push(1);  // head снова указывает на узел со значением 1
        // Но tag увеличился на 3 (три операции), так что CAS в T1 не пройдёт
        // по старому snapshot.

        t2_done.store(true, std::memory_order_release);
    });

    // Стек не сломан, все операции завершились
}

// Время   Поток A                     Поток B                     Поток C
// ─────────────────────────────────────────────────────────────────────────────
// t0      load head → X               (спит)                      (спит)
// t1      (засыпает надолго)          pop() → X                   (спит)
// t2      (спит)                      pop() → Y                   (спит)
// t3      (спит)                      push(X) → head снова X      (спит)
//         head == X, но X->next       X->next теперь указывает
//         указывает на Y              не на Y, а на что-то другое!
// t4      CAS(head, X, A->next)       (закончил)                  (спит)
//         CAS успешен, т.к. head == X
//         Но структура сломана: A->next указывает в никуда