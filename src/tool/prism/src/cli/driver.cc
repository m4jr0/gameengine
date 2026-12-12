// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "driver.h"
#include "prism/compiler.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"
#include "prism/generator/cpp/cpp_generator.h"

namespace prism {
namespace {
void PrintUsage() {
  std::puts(
      "Usage: prismc -i <file.prism> [--generator cpp --output <header>]");
  std::puts("  --header-path <path>  Logical include path for the guard");
  std::puts("  -I <directory>  Import root (repeatable)");
  std::puts("  --bindings <path>  C++ binding file");
  std::puts("  -h, --help    Show this help");
}

struct Options {
  std::string_view input{};
  std::string_view generator{};
  std::string_view output{};
  std::string_view header_path{};
  std::string_view bindings{};
  std::vector<std::filesystem::path> import_roots{};
};

bool ParseOptions(int argc, char** argv, Options& options) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view option{argv[i]};

    if (option == "-I" || option == "--import-dir") {
      if (++i == argc || !*argv[i] || argv[i][0] == '-') return false;
      options.import_roots.emplace_back(argv[i]);
      continue;
    }

    std::string_view* target{nullptr};

    if (option == "-i" || option == "--input") {
      target = &options.input;
    } else if (option == "-g" || option == "--generator")
      target = &options.generator;
    else if (option == "--bindings") {
      target = &options.bindings;
    } else if (option == "--header-path")
      target = &options.header_path;
    else if (option == "-o" || option == "--output") {
      target = &options.output;
    } else {
      return false;
    }

    if (!target->empty() || ++i == argc) return false;
    *target = argv[i];
    if (target->empty() || target->starts_with('-')) return false;
  }

  return !options.input.empty() &&
         ((options.generator.empty() && options.output.empty() &&
           options.header_path.empty() && options.bindings.empty()) ||
          (options.generator == "cpp" && !options.output.empty()));
}

bool ReadSource(const char* path, std::string& content) {
  std::ifstream file{path, std::ios::binary};
  if (!file) {
    std::fprintf(stderr, "Cannot open %s\n", path);
    return false;
  }

  char buffer[4096];
  while (file.read(buffer, sizeof(buffer))) {
    content.append(buffer, sizeof(buffer));
  }

  content.append(buffer, static_cast<std::size_t>(file.gcount()));
  if (file.bad() || !file.eof()) {
    std::fprintf(stderr, "Cannot read %s\n", path);
    return false;
  }

  return true;
}

void PrintDiagnostics(const char* path, const CompileResult& result) {
  for (const auto& diagnostic : result.diagnostics) {
    std::fprintf(stderr, "%s:%zu:%zu: %s\n", path, diagnostic.span.start.line,
                 diagnostic.span.start.column, diagnostic.message);
  }
}

bool CheckOutputPath(const Options& options) {
  std::error_code path_error;
  const bool same_file{std::filesystem::equivalent(
      options.input.data(), options.output.data(), path_error)};

  if (options.input == options.output || same_file ||
      (!options.bindings.empty() &&
       (options.bindings == options.output ||
        std::filesystem::equivalent(options.bindings.data(),
                                    options.output.data(), path_error)))) {
    std::fputs("Input and output must differ\n", stderr);
    return false;
  }

  return true;
}

bool WriteOutput(const char* path, const std::string& content) {
  std::ofstream output{path, std::ios::binary};
  output << content;
  output.close();

  if (!output) {
    std::fputs("Cannot write output file\n", stderr);
    return false;
  }

  return true;
}

bool ReadBindings(const Options& options, CppBindings& bindings) {
  if (options.bindings.empty()) return true;

  std::string content;
  if (!ReadSource(options.bindings.data(), content)) return false;

  std::istringstream input{content};
  std::string line;
  CppBindings parsed;

  while (std::getline(input, line)) {
    std::istringstream row{line};
    std::string key, value, extra;

    if (!(row >> key) || key.starts_with('#')) continue;

    if (key == "native") {
      std::string type, header;
      if (!(row >> value >> type >> header) || (row >> extra) ||
          header.size() < 3 || header.front() != '"' || header.back() != '"' ||
          !parsed.native_types
               .emplace(
                   value,
                   CppNativeBinding{type, header.substr(1, header.size() - 2)})
               .second) {
        return false;
      }

      continue;
    }

    if (!(row >> value) || (row >> extra)) return false;

    if (key == "include") {
      if (value.size() < 3 ||
          !((value.front() == '<' && value.back() == '>') ||
            (value.front() == '"' && value.back() == '"'))) {
        return false;
      }

      parsed.includes.push_back(value);
    } else {
      PrimitiveType type{};
      if (!ResolvePrimitive(key, type) ||
          !parsed.types.emplace(type, value).second) {
        return false;
      }
    }
  }

  if (parsed.types.size() != CppBindings::Standard().types.size()) return false;
  bindings = std::move(parsed);
  return true;
}

bool GenerateOutput(const Options& options, const SemanticModel& model) {
  std::ostringstream generated;
  std::string error;
  const std::string header_path{
      options.header_path.empty()
          ? std::filesystem::path{options.output}.filename().generic_string()
          : std::string{options.header_path}};
  CppBindings bindings = CppBindings::Standard();
  if (!ReadBindings(options, bindings)) {
    std::fputs("Invalid C++ bindings file\\n", stderr);
    return false;
  }
  if (!CppGenerator{std::move(bindings)}.Generate(model, header_path, generated,
                                                  error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return false;
  }

  return CheckOutputPath(options) &&
         WriteOutput(options.output.data(), generated.str());
}

// Index source files by their root-relative paths. Resolve declarations
// from parsed namespaces, not from assumptions about file naming.
class ModuleResolver {
 public:
  explicit ModuleResolver(const Options& options) : options_{options} {}

  bool Index() {
    for (const auto& root : options_.import_roots) {
      std::error_code error;
      std::filesystem::recursive_directory_iterator end;

      for (std::filesystem::recursive_directory_iterator it{root, error};
           !error && it != end; it.increment(error)) {
        if (it->path().extension() != ".prism" || !it->is_regular_file(error)) {
          continue;
        }

        const auto path = std::filesystem::canonical(it->path(), error);
        if (error) break;

        auto header = it->path().lexically_relative(root);
        header.replace_extension(".generated.h");

        const auto logical = header.generic_string();
        if (const auto [entry, inserted] = files_.emplace(path, logical);
            !inserted && entry->second != logical) {
          return false;
        }
      }

      if (error) return false;
    }

    return true;
  }

  CompileResult Compile(const std::filesystem::path& path,
                        std::string_view source) {
    active_.insert(path);

    auto result = Compiler{}.Compile(
        source, [this](const auto& segments, auto& imported) {
          return Resolve(segments, imported);
        });

    active_.erase(path);
    return result;
  }

  bool ProtectOutput() const {
    if (options_.output.empty()) return true;

    for (const auto& [path, header] : files_) {
      std::error_code error;

      if (std::filesystem::equivalent(path, options_.output.data(), error)) {
        return false;
      }
    }

    return true;
  }

 private:
  bool Resolve(const std::vector<std::string_view>& segments,
               DeclaredType& imported) {
    std::filesystem::path selected;
    bool is_external{false};

    for (const auto& [path, header] : files_) {
      std::string source;

      if (!ReadSource(path.string().c_str(), source)) {
        return false;
      }

      Lexer lexer{source};
      Parser parser{lexer};
      CompilationUnit unit;
      std::vector<Diagnostic> diagnostics;

      if (!parser.ParseCompilationUnit(unit, diagnostics)) {
        CompileResult failure;
        failure.diagnostics = std::move(diagnostics);
        PrintDiagnostics(path.string().c_str(), failure);
        return false;
      }

      if (segments.size() != unit.namespace_segments.size() + 1) {
        continue;
      }

      if (!std::equal(unit.namespace_segments.begin(),
                      unit.namespace_segments.end(), segments.begin())) {
        continue;
      }

      for (const auto& structure : unit.structures) {
        if (structure.name != segments.back()) continue;
        if (!selected.empty()) return false;
        selected = path;
      }

      for (const auto name : unit.external_types) {
        if (name != segments.back()) continue;
        if (!selected.empty()) return false;
        selected = path;
        is_external = true;
      }
    }

    if (selected.empty() || active_.contains(selected)) {
      if (!selected.empty()) std::fputs("Circular import\n", stderr);
      return false;
    }

    if (!validated_.contains(selected)) {
      std::string source;
      if (!ReadSource(selected.string().c_str(), source)) return false;

      auto result = Compile(selected, source);

      if (!result.Succeeded()) {
        PrintDiagnostics(selected.string().c_str(), result);
        return false;
      }

      validated_.insert(selected);
    }

    imported.name = segments.back();

    for (std::size_t i = 0; i + 1 < segments.size(); ++i) {
      imported.namespace_segments.emplace_back(segments[i]);
    }

    imported.is_external = is_external;

    if (!is_external) imported.header_path = files_.at(selected);
    return true;
  }

  const Options& options_;
  std::map<std::filesystem::path, std::string> files_;
  std::set<std::filesystem::path> active_;
  std::set<std::filesystem::path> validated_;
};

bool CompileFile(const Options& options) {
  std::string content{};
  if (!ReadSource(options.input.data(), content)) return false;

  ModuleResolver resolver{options};
  if (!resolver.Index() || !resolver.ProtectOutput()) {
    std::fputs("Invalid import roots or output path\n", stderr);
    return false;
  }

  std::error_code error;
  const auto path = std::filesystem::canonical(options.input.data(), error);

  if (error) return false;

  const auto result{resolver.Compile(path, content)};
  PrintDiagnostics(options.input.data(), result);

  if (!result.Succeeded()) return false;

  return options.generator.empty() || GenerateOutput(options, result.model);
}
}  // namespace

int RunCommandLine(int argc, char** argv) {
  if (argc == 2 && (std::string_view{argv[1]} == "-h" ||
                    std::string_view{argv[1]} == "--help")) {
    PrintUsage();
    return EXIT_SUCCESS;
  }

  Options options{};
  if (!ParseOptions(argc, argv, options)) {
    PrintUsage();
    return EXIT_FAILURE;
  }

  return CompileFile(options) ? EXIT_SUCCESS : EXIT_FAILURE;
}
}  // namespace prism
