#include "prism/compiler.h"

#include <array>
#include <optional>
#include <utility>

namespace prism {
namespace {
constexpr bool IsLetter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

constexpr bool IsDigit(char c) { return c >= '0' && c <= '9'; }

constexpr bool IsSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

constexpr std::array<std::pair<std::string_view, Primitive>, 11> kPrimitives{{
    {"bool", Primitive::Bool}, {"s8", Primitive::S8},
    {"s16", Primitive::S16}, {"s32", Primitive::S32},
    {"s64", Primitive::S64}, {"u8", Primitive::U8},
    {"u16", Primitive::U16}, {"u32", Primitive::U32},
    {"u64", Primitive::U64}, {"f32", Primitive::F32},
    {"f64", Primitive::F64}}};

std::optional<Primitive> FindPrimitive(std::string_view name) {
  for (const auto& [spelling, type] : kPrimitives) {
    if (name == spelling) return type;
  }
  return std::nullopt;
}

enum class TokenKind { Identifier, Open, Close, Semicolon, End, Invalid };

struct Token {
  TokenKind kind;
  std::string_view text;
  std::size_t offset;
};

class Lexer {
 public:
  explicit Lexer(std::string_view source) : source_{source} {}

  Token Next() {
    while (offset_ < source_.size()) {
      if (IsSpace(source_[offset_])) {
        ++offset_;
      } else if (source_.substr(offset_, 2) == "//") {
        while (offset_ < source_.size() && source_[offset_] != '\n') {
          ++offset_;
        }
      } else {
        break;
      }
    }

    const auto start = offset_;
    if (start == source_.size()) return {TokenKind::End, {}, start};
    const auto c = source_[offset_++];
    auto kind = TokenKind::Invalid;
    if (IsLetter(c)) {
      kind = TokenKind::Identifier;
      while (offset_ < source_.size() &&
             (IsLetter(source_[offset_]) || IsDigit(source_[offset_]))) {
        ++offset_;
      }
    } else if (c == '{') {
      kind = TokenKind::Open;
    } else if (c == '}') {
      kind = TokenKind::Close;
    } else if (c == ';') {
      kind = TokenKind::Semicolon;
    }
    return {kind, source_.substr(start, offset_ - start), start};
  }

 private:
  std::string_view source_;
  std::size_t offset_{0};
};

class Parser {
 public:
  explicit Parser(std::string_view source)
      : lexer_{source}, token_{lexer_.Next()} {}

  CompileResult Run() {
    while (token_.kind != TokenKind::End) {
      if (!ParseStructure()) {
        result_.structures.clear();
        break;
      }
    }
    return std::move(result_);
  }

 private:
  void Advance() { token_ = lexer_.Next(); }

  bool Fail(std::string message) {
    result_.diagnostics.push_back({token_.offset, std::move(message)});
    return false;
  }

  bool Expect(TokenKind kind, std::string message) {
    if (token_.kind != kind) return Fail(std::move(message));
    Advance();
    return true;
  }

  bool ReadName(std::string& name) {
    if (token_.kind != TokenKind::Identifier ||
        token_.text == "struct" || token_.text == "property" ||
        FindPrimitive(token_.text)) {
      return Fail("expected a non-reserved identifier");
    }
    name = token_.text;
    Advance();
    return true;
  }

  bool ParseStructure() {
    if (token_.kind != TokenKind::Identifier || token_.text != "struct") {
      return Fail("expected 'struct'");
    }
    Advance();
    Structure structure;
    if (!ReadName(structure.name)) return false;
    for (const auto& previous : result_.structures) {
      if (previous.name == structure.name) return Fail("duplicate structure");
    }
    if (!Expect(TokenKind::Open, "expected '{'")) return false;
    while (token_.kind != TokenKind::Close) {
      if (token_.kind != TokenKind::Identifier || token_.text != "property") {
        return Fail("expected 'property' or '}'");
      }
      Advance();
      const auto type = FindPrimitive(token_.text);
      if (token_.kind != TokenKind::Identifier || !type) {
        return Fail("expected a primitive type");
      }
      Advance();
      Field field{*type, {}};
      if (!ReadName(field.name)) return false;
      for (const auto& previous : structure.fields) {
        if (previous.name == field.name) return Fail("duplicate property");
      }
      if (!Expect(TokenKind::Semicolon, "expected ';'")) return false;
      structure.fields.push_back(std::move(field));
    }
    Advance();
    result_.structures.push_back(std::move(structure));
    return true;
  }

  Lexer lexer_;
  Token token_;
  CompileResult result_;
};
}  // namespace

CompileResult Compile(std::string_view source) {
  return Parser{source}.Run();
}
}  // namespace prism
