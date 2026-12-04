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

            if (snapshot.ptr == nullptr) {
                return std::nullopt;
            }

            Node* next = snapshot.ptr->next;
            TaggedPtr new_head{next, snapshot.tag + 1};

            if (head_.compare_exchange_weak(snapshot, new_head,
                                            std::memory_order_acq_rel,
                                            std::memory_order_acquire)) {
                T data = std::move(snapshot.ptr->data);
                return data;
            }
        }
    }

    [[nodiscard]] bool empty() const {
        return head_.load(std::memory_order_acquire).ptr == nullptr;
    }

private:
    std::atomic<TaggedPtr> head_;
};

} // namespace chat