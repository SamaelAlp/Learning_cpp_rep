#pragma once

#include <array>
#include <cstddef>
#include <stdexcept>

namespace chat {

template <typename T, std::size_t N>
class RingBuffer {
public:
    class iterator;
    class const_iterator;

    RingBuffer() : size_(0), head_(0) {}

    RingBuffer(const RingBuffer&) = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;

    RingBuffer(RingBuffer&& other) noexcept
        : data_(std::move(other.data_))
        , size_(other.size_)
        , head_(other.head_)
    {
        other.size_ = 0;
        other.head_ = 0;
    }

    RingBuffer& operator=(RingBuffer&& other) noexcept {
        if (this != &other) {
            data_ = std::move(other.data_);
            size_ = other.size_;
            head_ = other.head_;
            other.size_ = 0;
            other.head_ = 0;
        }
        return *this;
    }

    void push_back(const T& value) {
        if (size_ == N) {
            head_ = (head_ + 1) % N;
        } else {
            ++size_;
        }
        data_[(head_ + size_ - 1) % N] = value;
    }

    void push_back(T&& value) {
        if (size_ == N) {
            head_ = (head_ + 1) % N;
        } else {
            ++size_;
        }
        data_[(head_ + size_ - 1) % N] = std::move(value);
    }

    void clear() noexcept {
        size_ = 0;
        head_ = 0;
    }

    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return N; }
    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] const T& operator[](std::size_t index) const {
        if (index >= size_) throw std::out_of_range("RingBuffer index out of range");
        return data_[(head_ + index) % N];
    }

    [[nodiscard]] T& operator[](std::size_t index) {
        if (index >= size_) throw std::out_of_range("RingBuffer index out of range");
        return data_[(head_ + index) % N];
    }

    [[nodiscard]] const T& at(std::size_t index) const {
        if (index >= size_) throw std::out_of_range("RingBuffer index out of range");
        return data_[(head_ + index) % N];
    }

    [[nodiscard]] T& at(std::size_t index) {
        if (index >= size_) throw std::out_of_range("RingBuffer index out of range");
        return data_[(head_ + index) % N];
    }

    iterator begin() noexcept;
    iterator end() noexcept;
    const_iterator begin() const noexcept;
    const_iterator end() const noexcept;
    const_iterator cbegin() const noexcept;
    const_iterator cend() const noexcept;

private:
    std::array<T, N> data_;
    std::size_t size_;
    std::size_t head_;
};

// ═══════════════════════════════════════════════════════════════
// iterator — вложенный класс
// ═══════════════════════════════════════════════════════════════
template <typename T, std::size_t N>
class RingBuffer<T, N>::iterator {
public:
    using iterator_category = std::random_access_iterator_tag;
    using value_type = T;
    using difference_type = std::ptrdiff_t;
    using pointer = T*;
    using reference = T&;

    iterator() : buf_(nullptr), index_(0) {}

    iterator(RingBuffer* buf, std::size_t index) : buf_(buf), index_(index) {}

    reference operator*() const { return (*buf_)[index_]; }
    pointer operator->() const { return &(*buf_)[index_]; }

    iterator& operator++() { ++index_; return *this; }
    iterator operator++(int) { iterator tmp = *this; ++index_; return tmp; }
    iterator& operator--() { --index_; return *this; }
    iterator operator--(int) { iterator tmp = *this; --index_; return tmp; }

    iterator& operator+=(difference_type n) { index_ += n; return *this; }
    iterator& operator-=(difference_type n) { index_ -= n; return *this; }

    iterator operator+(difference_type n) const { return iterator(buf_, index_ + n); }
    iterator operator-(difference_type n) const { return iterator(buf_, index_ - n); }

    difference_type operator-(const iterator& other) const { return static_cast<difference_type>(index_) - static_cast<difference_type>(other.index_); }

    bool operator==(const iterator& other) const { return index_ == other.index_; }
    bool operator!=(const iterator& other) const { return index_ != other.index_; }
    bool operator<(const iterator& other) const { return index_ < other.index_; }
    bool operator<=(const iterator& other) const { return index_ <= other.index_; }
    bool operator>(const iterator& other) const { return index_ > other.index_; }
    bool operator>=(const iterator& other) const { return index_ >= other.index_; }

private:
    RingBuffer* buf_;
    std::size_t index_;
};

// ═══════════════════════════════════════════════════════════════
// const_iterator — вложенный класс
// ═══════════════════════════════════════════════════════════════
template <typename T, std::size_t N>
class RingBuffer<T, N>::const_iterator {
public:
    using iterator_category = std::random_access_iterator_tag;
    using value_type = const T;
    using difference_type = std::ptrdiff_t;
    using pointer = const T*;
    using reference = const T&;

    const_iterator() : buf_(nullptr), index_(0) {}

    const_iterator(const RingBuffer* buf, std::size_t index) : buf_(buf), index_(index) {}
    const_iterator(iterator it) : buf_(it.buf_), index_(it.index_) {}

    reference operator*() const { return (*buf_)[index_]; }
    pointer operator->() const { return &(*buf_)[index_]; }

    const_iterator& operator++() { ++index_; return *this; }
    const_iterator operator++(int) { const_iterator tmp = *this; ++index_; return tmp; }
    const_iterator& operator--() { --index_; return *this; }
    const_iterator operator--(int) { const_iterator tmp = *this; --index_; return tmp; }

    const_iterator& operator+=(difference_type n) { index_ += n; return *this; }
    const_iterator& operator-=(difference_type n) { index_ -= n; return *this; }

    const_iterator operator+(difference_type n) const { return const_iterator(buf_, index_ + n); }
    const_iterator operator-(difference_type n) const { return const_iterator(buf_, index_ - n); }

    difference_type operator-(const const_iterator& other) const { return static_cast<difference_type>(index_) - static_cast<difference_type>(other.index_); }

    bool operator==(const const_iterator& other) const { return index_ == other.index_; }
    bool operator!=(const const_iterator& other) const { return index_ != other.index_; }
    bool operator<(const const_iterator& other) const { return index_ < other.index_; }
    bool operator<=(const const_iterator& other) const { return index_ <= other.index_; }
    bool operator>(const const_iterator& other) const { return index_ > other.index_; }
    bool operator>=(const const_iterator& other) const { return index_ >= other.index_; }

private:
    const RingBuffer* buf_;
    std::size_t index_;
};

// ═══════════════════════════════════════════════════════════════
// Определения методов begin/end/cbegin/cend
// ═══════════════════════════════════════════════════════════════
template <typename T, std::size_t N>
typename RingBuffer<T, N>::iterator RingBuffer<T, N>::begin() noexcept {
    return iterator(this, 0);
}

template <typename T, std::size_t N>
typename RingBuffer<T, N>::iterator RingBuffer<T, N>::end() noexcept {
    return iterator(this, size_);
}

template <typename T, std::size_t N>
typename RingBuffer<T, N>::const_iterator RingBuffer<T, N>::begin() const noexcept {
    return const_iterator(this, 0);
}

template <typename T, std::size_t N>
typename RingBuffer<T, N>::const_iterator RingBuffer<T, N>::end() const noexcept {
    return const_iterator(this, size_);
}

template <typename T, std::size_t N>
typename RingBuffer<T, N>::const_iterator RingBuffer<T, N>::cbegin() const noexcept {
    return const_iterator(this, 0);
}

template <typename T, std::size_t N>
typename RingBuffer<T, N>::const_iterator RingBuffer<T, N>::cend() const noexcept {
    return const_iterator(this, size_);
}

}