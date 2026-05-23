#pragma once
#include <cassert>
#include <cstdlib>
#include <new>
#include <utility>
#include<memory>

//---------RawMemory---------
template <typename T>
class RawMemory {
public:
    RawMemory() = default;

    explicit RawMemory(size_t capacity)
        : buffer_(Allocate(capacity))
        , capacity_(capacity) {
    }
    RawMemory(const RawMemory&) = delete;
    RawMemory& operator=(const RawMemory& rhs) = delete;

    RawMemory(RawMemory&& other) noexcept {
        Swap(other);
    }

    RawMemory& operator=(RawMemory&& rhs) noexcept {
        if (this != &rhs) {
            Swap(rhs);
        }
        return *this;
    }

    ~RawMemory() {
        Deallocate(buffer_);
    }

    T* operator+(size_t offset) noexcept {
        assert(offset <= capacity_);
        return buffer_ + offset;
    }

    const T* operator+(size_t offset) const noexcept {
        return const_cast<RawMemory&>(*this) + offset;
    }

    const T& operator[](size_t index) const noexcept {
        return const_cast<RawMemory&>(*this)[index];
    }

    T& operator[](size_t index) noexcept {
        assert(index < capacity_);
        return buffer_[index];
    }

    void Swap(RawMemory& other) noexcept {
        std::swap(buffer_, other.buffer_);
        std::swap(capacity_, other.capacity_);
    }

    const T* GetAddress() const noexcept {
        return buffer_;
    }

    T* GetAddress() noexcept {
        return buffer_;
    }

    size_t Capacity() const {
        return capacity_;
    }

private:
    // Выделяет сырую память под n элементов и возвращает указатель на неё
    static T* Allocate(size_t n) {
        return n != 0 ? static_cast<T*>(operator new(n * sizeof(T))) : nullptr;
    }

    // Освобождает сырую память, выделенную ранее по адресу buf при помощи Allocate
    static void Deallocate(T* buf) noexcept {
        operator delete(buf);
    }

    T* buffer_ = nullptr;
    size_t capacity_ = 0;
};

//---------Vector-----------
template <typename T>
class Vector {
public:
    using iterator = T*;
    using const_iterator = const T*;

    Vector()noexcept = default;

    explicit Vector(size_t size)
        : data_(size)
        , size_(size)  //
    {
        std::uninitialized_value_construct_n(data_.GetAddress(), size);
    }

    Vector(const Vector& other): data_(other.size_)
        , size_(other.size_)  //
    {
        std::uninitialized_copy_n(other.data_.GetAddress(), other.size_, data_.GetAddress());
    }

    Vector(Vector&& other) noexcept {
        Swap(other);
    }

    Vector& operator=(const Vector& rhs) {
        if (this != &rhs) {
            if (rhs.size_ > data_.Capacity()) {
                Vector rhs_copy(rhs);
                Swap(rhs_copy);
            } else {
                AssignWithoutRealloc(rhs);
            }
        }
        return *this;
    }

    Vector& operator=(Vector&& rhs) noexcept {
        if (this != &rhs) {
            Swap(rhs);
        }
        return *this;
    }

    void Swap(Vector& other) noexcept {
        std::swap(data_, other.data_);
        std::swap(size_, other.size_);
    }

    iterator begin() noexcept {
        return data_.GetAddress();
    }
    iterator end() noexcept {
        return data_.GetAddress() + size_;
    }
    const_iterator begin() const noexcept{
        return data_.GetAddress();
    }
    const_iterator end() const noexcept{
        return data_.GetAddress() + size_;
    }
    const_iterator cbegin() const noexcept{
        return begin();
    }
    const_iterator cend() const noexcept{
        return end();
    }

    template <typename... Args>
    iterator Emplace(const_iterator pos, Args&&... args){
        assert(begin() <= pos && pos <= end());
        size_t index = pos - begin();
        iterator non_const_pos = begin() + index;
        if (pos == end()) {
            try {
                return &EmplaceBack(std::forward<Args>(args)...);
            } catch (...) {
                throw;
            }
        }
        if (size_ < Capacity()) {
            try {
                iterator ptr = end();
                if constexpr (sizeof...(Args) == 1) {
                    ptr = IsElementFromThisVector(std::forward<Args>(args)...);
                }

                if (ptr != end()) {
                    return EmplaceNoReallocFromThisVector(non_const_pos, ptr);
                }
                return EmplaceNoRealloc(non_const_pos, std::forward<Args>(args)...);
            } catch (...) {
                throw;
            }
        }

        try {
            return EmplaceWithRealloc(index, std::forward<Args>(args)...);
        } catch (...) {
            throw;
        }
    }

    iterator Erase(const_iterator pos) noexcept(std::is_nothrow_move_assignable_v<T>){
        assert(begin() <= pos && pos < end());
        size_t index = pos - begin();
        iterator non_const_pos = begin() + index;
        std::move(non_const_pos + 1, end(), non_const_pos);
        PopBack();
        return non_const_pos;
    }
    iterator Insert(const_iterator pos, const T& value){
        return Emplace(pos, value);
    }
    iterator Insert(const_iterator pos, T&& value){
        return Emplace(pos, std::forward<T>(value));
    }

    void Reserve(size_t new_capacity) {
        if (new_capacity <= data_.Capacity()) {
            return;
        }
        RawMemory<T> new_data(new_capacity);
        try {
            if constexpr (std::is_nothrow_move_constructible_v<T> || !std::is_copy_constructible_v<T>) {
                std::uninitialized_move_n(data_.GetAddress(), size_, new_data.GetAddress());
            } else {
                std::uninitialized_copy_n(data_.GetAddress(), size_, new_data.GetAddress());
            }
        } catch (...) {
            throw;
        }
        std::destroy_n(data_.GetAddress(), size_);
        data_.Swap(new_data);
    }

    void Resize(size_t new_size) {
        if (size_ > new_size) {
            std::destroy_n(data_.GetAddress() + new_size, size_ - new_size);
        } else {
            Reserve(new_size);
            std::uninitialized_value_construct_n(data_.GetAddress() + size_, new_size - size_);
        }
        size_ = new_size;
    }

    void PushBack(const T& value) {
        EmplaceBack(value);
    }

    void PushBack(T&& value){
        EmplaceBack(std::forward<T>(value));
    }

    template <typename... Args>
    T& EmplaceBack(Args&&... args){
        if (size_ < Capacity()) {
            auto ptr = std::construct_at(data_.GetAddress() + size_, std::forward<Args>(args)...);
            ++size_;
            return *ptr;
        }
        RawMemory<T> buf(size_ == 0 ? 1 : size_ * 2);
        T* ptr = nullptr;
        try {
            ptr = std::construct_at(buf.GetAddress() + size_, std::forward<Args>(args)...);
        } catch (...) {
            throw;
        }

        try {
            if constexpr (std::is_nothrow_move_constructible_v<T> || !std::is_copy_constructible_v<T>){
                std::uninitialized_move_n(data_.GetAddress(), size_, buf.GetAddress());
            } else {
                std::uninitialized_copy_n(data_.GetAddress(), size_, buf.GetAddress());
            }
        } catch (...) {
            std::destroy_at(ptr);
            throw;
        }
        std::destroy_n(data_.GetAddress(), size_);
        data_.Swap(buf);
        ++size_;
        return *ptr;
    }


    void PopBack()  noexcept {
        assert(size_ > 0);
        std::destroy_at(data_.GetAddress() - 1 + size_--);
    }

    size_t Size() const noexcept {
        return size_;
    }

    size_t Capacity() const noexcept {
        return data_.Capacity();
    }

    const T& operator[](size_t index) const noexcept {
        return const_cast<Vector&>(*this)[index];
    }

    T& operator[](size_t index) noexcept {
        assert(index < size_);
        return data_[index];
    }

    ~Vector() {
        std::destroy_n(data_.GetAddress(), size_);
    }

private:
    RawMemory<T> data_;
    size_t size_ = 0;

    template <typename... Args>
    iterator EmplaceNoRealloc(iterator pos, Args&&... args){
        if constexpr (std::is_nothrow_move_constructible_v<T> || !std::is_copy_constructible_v<T>){
            std::uninitialized_move(end() - 1, end(), end());
            std::move_backward(pos, end(), end() + 1);
        } else {
            std::uninitialized_copy_n(end() - 1, 1, end());
            std::copy_backward(pos, end(), end() + 1);
        }
        std::destroy_at(pos);
        std::construct_at(pos, std::forward<Args>(args)...);
        ++size_;
        return pos;
    }

    iterator EmplaceNoReallocFromThisVector(iterator pos, iterator from) {
        T* arg = static_cast<T*>(operator new(sizeof(T)));
        iterator res;
        if constexpr (std::is_nothrow_move_constructible_v<T> || !std::is_copy_constructible_v<T>) {
            std::uninitialized_move(from, from + 1, arg);
            res = EmplaceNoRealloc(pos, std::move(*arg));
        } else {
            std::uninitialized_copy(from, from + 1, arg);
            res = EmplaceNoRealloc(pos, *arg);
        }
        std::destroy_at(arg);
        operator delete (arg);
        return res;
    }

    template <typename... Args>
    iterator EmplaceWithRealloc(size_t index, Args&&... args) {
        RawMemory<T> new_data(size_ == 0 ? 1 : size_ * 2);
        try {
            std::construct_at(new_data.GetAddress() + index, std::forward<Args>(args)...);
        } catch (...) {
            throw;
        }
        try {
            if constexpr (std::is_nothrow_move_constructible_v<T> || !std::is_copy_constructible_v<T>) {
                std::uninitialized_move_n(begin(), index, new_data.GetAddress());
            } else {
                std::uninitialized_copy_n(begin(), index, new_data.GetAddress());
            }
        } catch (...) {
            std::destroy_at(new_data.GetAddress() + index);
            throw;
        }
        try {
            if constexpr (std::is_nothrow_move_constructible_v<T> || !std::is_copy_constructible_v<T>) {
                std::uninitialized_move(begin() + index, end(), new_data.GetAddress() + index + 1);
            } else {
                std::uninitialized_copy(begin() + index, end(), new_data.GetAddress() + index + 1);
            }
        } catch (...) {
            std::destroy_n(new_data.GetAddress(), index + 1);
            throw;
        }
        std::destroy_n(data_.GetAddress(), size_);
        data_.Swap(new_data);
        ++size_;
        return begin() + index;
    }

    template<typename Arg>
    iterator IsElementFromThisVector(const Arg& arg) {
        if constexpr (std::is_same_v<std::decay_t<Arg>, T>) {
            const T* ptr = std::addressof(arg);
            return (cbegin() <= ptr && ptr < cend()) ? begin() + (ptr - cbegin()) : end();
        } else {
            // Если тип не совпадает, сразу возвращаем end()
            return end();
        }
    }

    void AssignWithoutRealloc(const Vector& rhs){
        std::copy(rhs.data_.GetAddress(), rhs.data_.GetAddress() + std::min(rhs.size_, size_), data_.GetAddress());
        if (rhs.size_ < size_) {
            std::destroy_n(data_.GetAddress() + rhs.size_, size_ - rhs.size_);
        } else {
            std::uninitialized_copy_n(rhs.data_.GetAddress() + size_, rhs.size_ - size_, data_.GetAddress());
        }
        size_ = rhs.size_;
    }
};
