#pragma once

#include <atomic>
#include <memory>
#include <optional>

namespace chat {

template <typename T>
class LockFreeStack {
private:
    struct Node {
        T data;
        Node* next;
        explicit Node(T val) : data(std::move(val)), next(nullptr) {}
    };

    struct TaggedPtr {
        Node* ptr = nullptr;
        std::uintptr_t tag = 0;

        TaggedPtr() = default;
        TaggedPtr(Node* p, std::uintptr_t t) : ptr(p), tag(t) {}

        bool operator==(const TaggedPtr& other) const {
            return ptr == other.ptr && tag == other.tag;
        }
    };

public:
    LockFreeStack() : head_(TaggedPtr{nullptr, 0}) {}

    ~LockFreeStack() {
        while (pop().has_value()) {}
    }

    LockFreeStack(const LockFreeStack&) = delete;
    LockFreeStack& operator=(const LockFreeStack&) = delete;

    void push(T value) {
        Node* new_node = new Node(std::move(value));

        while (true) {                                          // ← ВНЕШНИЙ ЦИКЛ
            // ВЕТКА 1: Чтение снапшота
            // Загружаем текущее значение head атомарно.
            // snapshot.ptr — указатель на текущую голову стека
            // snapshot.tag — счётчик версий для защиты от ABA
            TaggedPtr snapshot = head_.load(std::memory_order_acquire);
            // Почему acquire: мы хотим увидеть не только актуальный указатель,
            // но и все записи в узел, на который он указывает (его data и next).

            // ВЕТКА 2: Подготовка нового узла
            // Связываем новый узел с текущей головой.
            // Если CAS ниже провалится — мы просто повторим попытку с новым snapshot,
            // а new_node->next перезапишется. Это безопасно, т.к. new_node пока
            // никем не виден (мы его ещё не опубликовали через head_).
            new_node->next = snapshot.ptr;

            // ВЕТКА 3: Попытка атомарной замены
            TaggedPtr new_head{new_node, snapshot.tag + 1};
            // tag + 1: инкрементируем версию, чтобы даже если указатель совпадёт
            // с тем, что был раньше (сценарий ABA), версия будет другой.

            if (head_.compare_exchange_weak(                    // ← CAS
                    snapshot,                                   // expected: что мы ожидаем
                    new_head,                                   // desired: что хотим записать
                    std::memory_order_acq_rel,                  // success
                    std::memory_order_acquire))                 // failure
            {
                return;                                         // ВЕТКА 4: CAS успешен — выходим
                // acq_rel при успехе:
                //   release — чтобы другие потоки увидели new_node и его данные
                //   acquire — чтобы мы увидели актуальное состояние стека
            }
            // ВЕТКА 5: CAS не удался — повторяем
            // compare_exchange_weak при неудаче ОБНОВЛЯЕТ snapshot до актуального значения.
            // Это важно: мы не делаем повторный load вручную, CAS делает это за нас.
            // Почему weak, а не strong:
            //   - На x86 разницы нет (оба компилируются в lock cmpxchg)
            //   - На ARM/POWER weak = одна инструкция LL/SC, strong = цикл вокруг weak
            //   - Мы и так в цикле, поэтому spurious failure — не проблема
        }
    }

    std::optional<T> pop() {
        while (true) {                                          // ← ВНЕШНИЙ ЦИКЛ
            // ВЕТКА 1: Чтение снапшота
            TaggedPtr snapshot = head_.load(std::memory_order_acquire);

            // ВЕТКА 2: Проверка на пустоту
            if (snapshot.ptr == nullptr) {
                return std::nullopt;                            // Стек пуст — выходим без CAS
            }

            // ВЕТКА 3: Подготовка нового head
            // Читаем next текущего head.
            // ⚠️  ВАЖНО: snapshot.ptr->next может быть невалидным, если другой поток
            // уже освободил этот узел. В нашем учебном проекте мы НЕ освобождаем узлы
            // (см. раздел 3 ниже), поэтому use-after-free не происходит.
            // В продакшене здесь были бы hazard pointers или epoch reclamation.
            Node* next = snapshot.ptr->next;
            TaggedPtr new_head{next, snapshot.tag + 1};

            // ВЕТКА 4: Попытка CAS
            if (head_.compare_exchange_weak(
                    snapshot, new_head,
                    std::memory_order_acq_rel,                  // success
                    std::memory_order_acquire))                 // failure
            {
                // CAS успешен — мы "отрезали" голову стека.
                // Теперь snapshot.ptr — это наш узел, никто другой его не pop'нет.
                T data = std::move(snapshot.ptr->data);
                // ⚠️  УТЕЧКА ПАМЯТИ: мы НЕ делаем delete snapshot.ptr.
                // Причина: другой поток мог быть в середине pop() — он загрузил
                // snapshot.ptr в Ветке 1, но ещё не выполнил CAS. Если мы удалим
                // узел сейчас, тот поток получит use-after-free.
                // В продакшене: отложить удаление до конца эпохи (epoch reclamation)
                // или зарегистрировать указатель в hazard pointer.
                return data;
            }
            // ВЕТКА 5: CAS не удался
            // snapshot обновлён — повторяем попытку с актуальным head.
        }
    }

    [[nodiscard]] bool empty() const {
        return head_.load(std::memory_order_acquire).ptr == nullptr;
    }

private:
    std::atomic<TaggedPtr> head_;
};

} // namespace chat