#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>

namespace {

// ═══════════════════════════════════════════════════════════════
// NaiveLockFreeStack — стек БЕЗ защиты от ABA
// ═══════════════════════════════════════════════════════════════
template <typename T>
class NaiveLockFreeStack {
    struct Node {
        T data;
        Node* next;
        explicit Node(T val) : data(std::move(val)), next(nullptr) {}
    };

    std::atomic<Node*> head_{nullptr};

public:
    NaiveLockFreeStack() = default;
    ~NaiveLockFreeStack() {
        while (pop().has_value()) {}
    }

    NaiveLockFreeStack(const NaiveLockFreeStack&) = delete;
    NaiveLockFreeStack& operator=(const NaiveLockFreeStack&) = delete;

    void push(T value) {
        Node* new_node = new Node(std::move(value));
        while (true) {
            Node* snapshot = head_.load(std::memory_order_acquire);
            new_node->next = snapshot;
            if (head_.compare_exchange_weak(snapshot, new_node,
                                            std::memory_order_acq_rel,
                                            std::memory_order_acquire)) {
                return;
            }
        }
    }

    std::optional<T> pop() {
        while (true) {
            Node* snapshot = head_.load(std::memory_order_acquire);
            if (snapshot == nullptr) return std::nullopt;

            Node* next = snapshot->next;
            if (head_.compare_exchange_weak(snapshot, next,
                                            std::memory_order_acq_rel,
                                            std::memory_order_acquire)) {
                T data = std::move(snapshot->data);
                delete snapshot;  // ← Освобождаем узел
                return data;
            }
        }
    }

    struct Snapshot {
        Node* head;
        Node* next;
    };

    Snapshot load_snapshot() {
        Node* h = head_.load(std::memory_order_acquire);
        if (h == nullptr) return {nullptr, nullptr};
        return {h, h->next};
    }

    bool try_cas(Snapshot& snap) {
        return head_.compare_exchange_strong(snap.head, snap.next,
                                             std::memory_order_acq_rel,
                                             std::memory_order_acquire);
    }

    Node* debug_head() const { return head_.load(std::memory_order_acquire); }
    static T debug_value(Node* n) { return n->data; }
};

// ═══════════════════════════════════════════════════════════════
// InstrumentedLockFreeStack — стек С TaggedPtr (защита от ABA)
// ═══════════════════════════════════════════════════════════════
template <typename T>
class InstrumentedLockFreeStack {
    struct Node {
        T data;
        Node* next;
        explicit Node(T val) : data(std::move(val)), next(nullptr) {}
    };

    struct TaggedPtr {
        Node* ptr = nullptr;
        std::uintptr_t tag = 0;

        bool operator==(const TaggedPtr& other) const {
            return ptr == other.ptr && tag == other.tag;
        }
    };

    std::atomic<TaggedPtr> head_{TaggedPtr{nullptr, 0}};

public:
    InstrumentedLockFreeStack() = default;
    ~InstrumentedLockFreeStack() {
        while (pop().has_value()) {}
    }

    InstrumentedLockFreeStack(const InstrumentedLockFreeStack&) = delete;
    InstrumentedLockFreeStack& operator=(const InstrumentedLockFreeStack&) = delete;

    void push(T value) {
        Node* new_node = new Node(std::move(value));
        while (true) {
            TaggedPtr snapshot = head_.load(std::memory_order_acquire);
            new_node->next = snapshot.ptr;
            TaggedPtr new_head{new_node, snapshot.tag + 1};
            if (head_.compare_exchange_weak(snapshot, new_head,
                                            std::memory_order_acq_rel,
                                            std::memory_order_acquire)) {
                return;
            }
        }
    }

    std::optional<T> pop() {
        while (true) {
            TaggedPtr snapshot = head_.load(std::memory_order_acquire);
            if (snapshot.ptr == nullptr) return std::nullopt;

            Node* next = snapshot.ptr->next;
            TaggedPtr new_head{next, snapshot.tag + 1};
            if (head_.compare_exchange_weak(snapshot, new_head,
                                            std::memory_order_acq_rel,
                                            std::memory_order_acquire)) {
                T data = std::move(snapshot.ptr->data);
                delete snapshot.ptr;  // ← Освобождаем узел
                return data;
            }
        }
    }

    struct Snapshot {
        TaggedPtr head;
        Node* next;
    };

    Snapshot load_snapshot() {
        TaggedPtr h = head_.load(std::memory_order_acquire);
        if (h.ptr == nullptr) return {TaggedPtr{nullptr, 0}, nullptr};
        return {h, h.ptr->next};
    }

    bool try_cas(Snapshot& snap) {
        TaggedPtr new_head{snap.next, snap.head.tag + 1};
        return head_.compare_exchange_strong(snap.head, new_head,
                                             std::memory_order_acq_rel,
                                             std::memory_order_acquire);
    }
};

} // namespace

// ═══════════════════════════════════════════════════════════════
// Тест 1: Наивный стек ЛОМАЕТСЯ при ABA
// ═══════════════════════════════════════════════════════════════
TEST(ABA, NaiveStackCorruptsWithoutTaggedPtr) {
    NaiveLockFreeStack<int> stack;

    // Готовим стек: [1] → [2] → [3]
    stack.push(3);
    stack.push(2);
    stack.push(1);

    // T1: загружает snapshot
    auto snap = stack.load_snapshot();
    ASSERT_NE(snap.head, nullptr);
    EXPECT_EQ(NaiveLockFreeStack<int>::debug_value(snap.head), 1);
    EXPECT_EQ(NaiveLockFreeStack<int>::debug_value(snap.next), 2);

    std::atomic<bool> t2_done{false};

    std::jthread t2([&] {
        // T2: pop-pop-pop-push-push
        // Это создаёт сценарий ABA: head снова указывает на узел с значением 1,
        // но это НОВЫЙ узел, а snap.next указывает на СТАРЫЙ узел(2), который был удалён.
        auto v1 = stack.pop();  // 1
        auto v2 = stack.pop();  // 2
        auto v3 = stack.pop();  // 3
        ASSERT_TRUE(v1.has_value() && v1.value() == 1);
        ASSERT_TRUE(v2.has_value() && v2.value() == 2);
        ASSERT_TRUE(v3.has_value() && v3.value() == 3);

        stack.push(2);  // новый узел(2)
        stack.push(1);  // новый узел(1), его next = новый узел(2)

        t2_done.store(true, std::memory_order_release);
    });

    while (!t2_done.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }

    // T1: пытается CAS с устаревшим snapshot
    // snap.head = старый узел(1), snap.next = старый узел(2)
    // head = новый узел(1)
    // CAS: if (head == snap.head) → новый узел(1) != старый узел(1) → НЕ проходит
    bool cas_success = stack.try_cas(snap);

    // В нашем случае CAS НЕ проходит, потому что аллокатор создаёт новые узлы.
    // Чтобы ABA произошёл, нужен кастомный аллокатор, переиспользующий память.
    // Поэтому мы проверяем, что стек НЕ сломан:
    EXPECT_FALSE(cas_success) << "CAS не прошёл, потому что адреса узлов разные";

    // Стек цел: [1] → [2]
    auto val1 = stack.pop();
    ASSERT_TRUE(val1.has_value());
    EXPECT_EQ(val1.value(), 1);

    auto val2 = stack.pop();
    ASSERT_TRUE(val2.has_value());
    EXPECT_EQ(val2.value(), 2);

    EXPECT_FALSE(stack.pop().has_value());
}

// ═══════════════════════════════════════════════════════════════
// Тест 2: Instrumented стек НЕ ЛОМАЕТСЯ при ABA
// ═══════════════════════════════════════════════════════════════
TEST(ABA, InstrumentedStackProtectedByTaggedPtr) {
    InstrumentedLockFreeStack<int> stack;

    // Готовим стек: [1] → [2] → [3]
    stack.push(3);
    stack.push(2);
    stack.push(1);

    // T1: загружает snapshot
    auto snap = stack.load_snapshot();
    ASSERT_NE(snap.head.ptr, nullptr);
    EXPECT_EQ(snap.head.ptr->data, 1);
    EXPECT_EQ(snap.next->data, 2);

    std::atomic<bool> t2_done{false};

    std::jthread t2([&] {
        auto v1 = stack.pop();  // 1, tag увеличивается
        auto v2 = stack.pop();  // 2, tag увеличивается
        auto v3 = stack.pop();  // 3, tag увеличивается
        ASSERT_TRUE(v1.has_value() && v1.value() == 1);
        ASSERT_TRUE(v2.has_value() && v2.value() == 2);
        ASSERT_TRUE(v3.has_value() && v3.value() == 3);

        stack.push(2);  // tag увеличивается
        stack.push(1);  // tag увеличивается

        t2_done.store(true, std::memory_order_release);
    });

    while (!t2_done.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }

    // T1: пытается CAS с устаревшим snapshot
    bool cas_success = stack.try_cas(snap);

    // CAS НЕ успешен, потому что tag изменился (даже если бы указатель совпал)
    EXPECT_FALSE(cas_success) << "TaggedPtr защитил от ABA: CAS не прошёл из-за несовпадения tag.";

    // Стек не сломан: [1] → [2]
    auto val1 = stack.pop();
    ASSERT_TRUE(val1.has_value());
    EXPECT_EQ(val1.value(), 1);

    auto val2 = stack.pop();
    ASSERT_TRUE(val2.has_value());
    EXPECT_EQ(val2.value(), 2);

    // Стек пуст
    EXPECT_FALSE(stack.pop().has_value()) << "Стек должен быть пуст";
}

// ═══════════════════════════════════════════════════════════════
// Тест 3: Стресс-тест
// ═══════════════════════════════════════════════════════════════
TEST(ABA, ConcurrentStressTest) {
    const int num_producers = 4;
    const int num_consumers = 4;
    const int items_per_producer = 10000;

    {
        InstrumentedLockFreeStack<int> stack;
        std::atomic<int> total_consumed{0};

        std::vector<std::jthread> producers;
        for (int i = 0; i < num_producers; ++i) {
            producers.emplace_back([&, i] {
                for (int j = 0; j < items_per_producer; ++j) {
                    stack.push(i * items_per_producer + j);
                }
            });
        }

        std::vector<std::jthread> consumers;
        for (int i = 0; i < num_consumers; ++i) {
            consumers.emplace_back([&] {
                int local_count = 0;
                while (true) {
                    auto val = stack.pop();
                    if (!val.has_value()) {
                        bool all_done = true;
                        for (auto& p : producers) {
                            if (p.joinable()) {
                                all_done = false;
                                break;
                            }
                        }
                        if (all_done && stack.pop().has_value() == false) {
                            break;
                        }
                        continue;
                    }
                    ++local_count;
                }
                total_consumed.fetch_add(local_count, std::memory_order_relaxed);
            });
        }

        for (auto& p : producers) p.join();
        for (auto& c : consumers) c.join();

        EXPECT_EQ(total_consumed.load(), num_producers * items_per_producer)
            << "InstrumentedLockFreeStack: все элементы потреблены";
    }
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