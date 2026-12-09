#ifndef PRISM_CORE_VECTOR_H_
#define PRISM_CORE_VECTOR_H_

#include "prism/core/string.h"

namespace prism {
// Minimal owning vector for compiler data. Move-only, without an STL dependency.
template <typename T>
class Vector {
 public:
  Vector() = default;
  Vector(const Vector&) = delete;
  Vector& operator=(const Vector&) = delete;
  Vector(Vector&& other) noexcept
      : data_{other.data_}, size_{other.size_}, capacity_{other.capacity_} {
    other.data_ = nullptr;
    other.size_ = 0;
    other.capacity_ = 0;
  }
  Vector& operator=(Vector&& other) noexcept {
    if (this != &other) {
      delete[] data_;
      data_ = other.data_;
      size_ = other.size_;
      capacity_ = other.capacity_;
      other.data_ = nullptr;
      other.size_ = 0;
      other.capacity_ = 0;
    }
    return *this;
  }
  ~Vector() { delete[] data_; }

  void PushLast(T value) {
    if (size_ == capacity_) Grow();
    data_[size_++] = static_cast<T&&>(value);
  }
  void Clear() {
    for (Size i{0}; i < size_; ++i) data_[i] = T{};
    size_ = 0;
  }
  [[nodiscard]] Size GetSize() const { return size_; }
  [[nodiscard]] bool IsEmpty() const { return size_ == 0; }
  T& operator[](Size index) { return data_[index]; }
  const T& operator[](Size index) const { return data_[index]; }
  T* begin() { return data_; }
  T* end() { return data_ == nullptr ? nullptr : data_ + size_; }
  const T* begin() const { return data_; }
  const T* end() const { return data_ == nullptr ? nullptr : data_ + size_; }

 private:
  void Grow() {
    const Size capacity{capacity_ == 0 ? 4 : capacity_ * 2};
    T* next{new T[capacity]};
    for (Size i{0}; i < size_; ++i) next[i] = static_cast<T&&>(data_[i]);
    delete[] data_;
    data_ = next;
    capacity_ = capacity;
  }

  T* data_{nullptr};
  Size size_{0};
  Size capacity_{0};
};
}  // namespace prism

#endif  // PRISM_CORE_VECTOR_H_
