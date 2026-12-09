#ifndef PRISM_CORE_STRING_H_
#define PRISM_CORE_STRING_H_

namespace prism {
using Size = decltype(sizeof(0));

struct StringView {
  const char* data{nullptr};
  Size size{0};

  constexpr StringView() = default;
  constexpr StringView(const char* data, Size size) : data{data}, size{size} {}

  constexpr StringView(const char* literal) : data{literal} {
    if (literal != nullptr) {
      while (literal[size] != '\0') ++size;
    }
  }

  [[nodiscard]] constexpr bool Equals(StringView other) const {
    if (size != other.size) return false;
    for (Size i{0}; i < size; ++i) {
      if (data[i] != other.data[i]) return false;
    }
    return true;
  }
};

class String {
 public:
  String() = default;
  explicit String(StringView value) { Assign(value); }
  String(const String& other) { Assign(other.View()); }
  String(String&& other) noexcept : data_{other.data_}, size_{other.size_} {
    other.data_ = nullptr;
    other.size_ = 0;
  }
  ~String() { delete[] data_; }

  String& operator=(const String& other) {
    if (this != &other) Assign(other.View());
    return *this;
  }
  String& operator=(String&& other) noexcept {
    if (this != &other) {
      delete[] data_;
      data_ = other.data_;
      size_ = other.size_;
      other.data_ = nullptr;
      other.size_ = 0;
    }
    return *this;
  }

  [[nodiscard]] StringView View() const { return {data_, size_}; }
  [[nodiscard]] bool Equals(StringView value) const {
    return View().Equals(value);
  }
  [[nodiscard]] const char* GetData() const {
    return data_ != nullptr ? data_ : "";
  }

 private:
  void Assign(StringView value) {
    char* next{new char[value.size + 1]};
    for (Size i{0}; i < value.size; ++i) next[i] = value.data[i];
    next[value.size] = '\0';
    delete[] data_;
    data_ = next;
    size_ = value.size;
  }

  char* data_{nullptr};
  Size size_{0};
};
}  // namespace prism

#endif  // PRISM_CORE_STRING_H_
