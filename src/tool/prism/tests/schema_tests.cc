// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "prism/compiler.h"
#include "prism/generator/schema_generator.h"
#include "prism/schema/registry.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <limits>
#include <nlohmann/json.hpp>
#include <sstream>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

namespace {
using namespace prism::schema;

std::string Generate(const prism::CompileResult& result) {
  REQUIRE(result.Succeeded());

  std::ostringstream stream{};
  std::string error{};
  REQUIRE(prism::SchemaGenerator{}.Generate(result.model, {}, stream, error));

  return stream.str();
}

TEST_CASE(
    "Constraints belong to each type reference across a schema round trip",
    "[prism][schema]") {
  const auto result{prism::Compile(R"(
    namespace game;
    @sized extern type List<T>;
    struct Loadout {
      @max_length(1) @when(active == 1) @nonempty property List<u8> primary;
      @max_length(3) property List<u8> reserve;
      property List<u8> extra;
      property u8 active = 0;
    }
  )")};
  const auto json{Generate(result)};
  const Source sources[]{{"game", json}};
  Registry registry{};
  std::string error{};
  REQUIRE(registry.Load(sources, error));
  const auto* loadout{registry.FindType("game.Loadout")};
  REQUIRE(loadout != nullptr);

  // The lists share a declaration. Neither their elements nor the third
  // list inherit the limits on the first two fields.
  const auto check{[](const auto& fields) {
    REQUIRE(fields.size() == 4);
    CHECK(
        std::get<prism::LengthConstraints>(fields[0].type.constraints)
            .max_length == 1);
    CHECK(
        std::get<prism::LengthConstraints>(fields[1].type.constraints)
            .max_length == 3);
    CHECK(std::holds_alternative<std::monostate>(fields[2].type.constraints));
    REQUIRE(fields[0].type.arguments.size() == 1);
    CHECK(
        std::holds_alternative<std::monostate>(
            fields[0].type.arguments.front().constraints));
    REQUIRE(fields[0].conditional.size() == 1);
    const auto& group{fields[0].conditional.front()};
    CHECK(group.condition.property == "active");
    CHECK(std::get<prism::LengthConstraints>(group.constraints).nonempty);
    CHECK(fields[1].conditional.empty());
  }};

  check(result.model.structures.at(0).properties);
  check(loadout->properties);
  CHECK(
      loadout->properties[0].type.definition ==
      loadout->properties[1].type.definition);
}

TEST_CASE(
    "Schema ownership and version compatibility are independent",
    "[prism][schema]") {
  auto json{Generate(prism::Compile("struct Item {}"))};
  const prism::SchemaGenerator generator{};
  REQUIRE(generator.OwnsOutput(json));

  constexpr std::string_view kVersion{"\"format_version\": "};
  const auto position{json.find(kVersion)};
  REQUIRE(position != std::string::npos);

  json.insert(position + kVersion.size(), "9");
  CHECK(generator.OwnsOutput(json));

  const Source sources[]{{"obsolete", json}};
  Registry registry{};
  std::string error{};
  CHECK_FALSE(registry.Load(sources, error));
  CHECK(error.find("unsupported Prism schema format") != std::string::npos);

  const auto marker{json.find("prismc/schema")};
  REQUIRE(marker != std::string::npos);

  json.replace(marker, 1, "X");
  CHECK_FALSE(generator.OwnsOutput(json));
}

TEST_CASE(
    "Prism checks enum definitions and defaults on schema load",
    "[prism][schema]") {
  auto document = nlohmann::json::parse(Generate(prism::Compile(R"(
    enum E : u8 { @reserved Missing = 0; @alias("first") A = 1; B = 2; }
    struct Item { property E e = E.B; }
  )")));

  auto& members{document["types"][0]["members"]};

  SECTION("composite flag uses an undeclared bit") {
    document["types"][0]["flags"] = true;
    members[2]["value"] = 3;
    document["types"][1]["properties"][0]["default"] = 3;
  }

  SECTION("duplicate spelling") { members[2]["alias"] = "first"; }
  SECTION("duplicate value") { members[2]["value"] = 1; }
  SECTION("storage overflow") { members[2]["value"] = 256; }

  SECTION("reserved default") {
    document["types"][1]["properties"][0]["default"] = 0;
  }

  const auto json{document.dump()};
  const Source sources[]{{"invalid", json}};
  Registry registry{};
  std::string error{};
  CHECK_FALSE(registry.Load(sources, error));
}

TEST_CASE("Prism checks equality rules on schema load", "[prism][schema]") {
  auto document = nlohmann::json::parse(Generate(prism::Compile(R"(
    struct Scores {
      @range(1, 3) @not_equal(2) property u8 score = 1;
    }
  )")));
  auto& rules = document["types"][0]["properties"][0]["constraints"];
  SECTION("out of range") { rules["equal"] = 256; }
  SECTION("invalid default") { rules["equal"] = 3; }
  SECTION("empty exclusion list") {
    rules["not_equal"] = nlohmann::json::array();
  }
  SECTION("missing list") { rules["not_equal"] = 1; }
  SECTION("repeated exclusion") { rules["not_equal"] = {2, 2}; }
  SECTION("invalid exclusion") { rules["not_equal"] = {-1, 2}; }
  SECTION("no remaining value") {
    document["types"][0]["properties"][0].erase("default");
    rules["not_equal"] = {1, 2, 3};
  }

  const auto json{document.dump()};
  const Source sources[]{{"invalid", json}};
  Registry registry{};
  std::string error{};
  CHECK_FALSE(registry.Load(sources, error));
}

TEST_CASE(
    "Prism rejects inconsistent conditional schema rules", "[prism][schema]") {
  auto document = nlohmann::json::parse(Generate(prism::Compile(R"(
    struct S {
      @when(mode == 1) @zero property u8 delay = 0;
      property u8 mode = 0;
    }
  )")));

  auto& field = document["types"][0]["properties"][0];
  auto& group{field["constraints"]["when"][0]};
  auto& rules{group["constraints"]};

  SECTION("missing expected value") { rules.erase("equal"); }
  SECTION("missing excluded value") {
    rules["not_equal"] = nlohmann::json::array();
  }
  SECTION("expected value overflows property") { rules["equal"] = 256; }
  SECTION("negative unsigned operand") { rules["exclusive_max"] = 0; }
  SECTION("unexpected field") { group["extra"] = true; }
  SECTION("message key without a message") {
    rules["equal"] = {{"value", 0}, {"key", "mode"}};
  }

  SECTION("removed conditional relationship") {
    field["constraints"] = {
        {"relations",
         {{{"rule", "zero_if"}, {"property", "mode"}, {"equals", 1}}}}};
  }

  SECTION("unexpected trigger on an ordinary comparison") {
    rules["relations"] = {
        {{"rule", "less_equal"}, {"property", "mode"}, {"equals", 1}}};
  }

  SECTION("defaults violate trigger") {
    field["default"] = 1;
    document["types"][0]["properties"][1]["default"] = 1;
  }

  SECTION("unconditional rule excludes the required zero") {
    field["constraints"]["not_equal"] = nlohmann::json::array({0});
    field.erase("default");
  }

  SECTION("missing trigger") { group["condition"].erase("equals"); }
  SECTION("length of a scalar") { rules["nonempty"] = true; }
  SECTION("conflicting signs") {
    rules["not_equal"] = nlohmann::json::array({0});
  }

  SECTION("redundant presence") {
    field["required"] = true;
    group["required"] = true;
  }

  const auto json{document.dump()};
  const Source sources[]{{"invalid", json}};
  Registry registry{};
  std::string error{};
  CHECK_FALSE(registry.Load(sources, error));
}

TEST_CASE(
    "Prism resolves generated modules before publishing them",
    "[prism][schema]") {
  Registry registry{};
  std::string error{};

  {
    const auto common{prism::Compile(R"(
      namespace shared;
      extern type Fixed<T, u8 N>;
      extern const u32 Limit;
      struct Item { property u32 id; }
    )")};
    const auto shared{Generate(common)};

    const auto game{Generate(
        prism::Compile(
            R"(
      namespace game;
      import shared.Fixed;
      import shared.Limit;
      import shared.Item;
      extern type Point { constructor(f32, f32); }
      struct Player {
        property Health health;
        property Fixed<Fixed<Item, 2>, 3> items;
        property Point position = Point(0.5, 1.0);
        property u32 count = Limit;
      }
      struct Health {
        property u64 maximum = 18446744073709551615;
        property s64 minimum = -9223372036854775808;
        property bool enabled = false;
        property f32 current;
      }
    )",
            [&](const auto& segments, prism::Symbol& symbol) {
              if (segments.back() == "Fixed")
                symbol = common.model.external_types.front();
              else if (segments.back() == "Limit")
                symbol = common.model.external_constants.front();
              else
                symbol = prism::DeclaredType{
                    .name = "Item",
                    .namespace_segments = {"shared"},
                    .header_path = "item.h"};

              return true;
            }))};

    const Source sources[]{{"game", game}, {"shared", shared}};
    const auto loaded{registry.Load(sources, error)};
    INFO(error);
    REQUIRE(loaded);

    const auto* original{registry.FindType("game.Player")};
    REQUIRE(original);

    const Source missing[]{{"game", game}};
    CHECK_FALSE(registry.Load(missing, error));
    CHECK(error.find("shared.Fixed") != std::string::npos);

    auto changed = nlohmann::json::parse(shared);
    changed["external_types"][0]["parameters"][1]["type"] = "u16";
    const auto stale{changed.dump()};
    const Source incompatible[]{{"shared", stale}, {"game", game}};
    CHECK_FALSE(registry.Load(incompatible, error));
    CHECK(error.find("incompatible import") != std::string::npos);
    CHECK(registry.FindType("game.Player") == original);
  }

  const auto* player{registry.FindType("game.Player")};
  REQUIRE(player);
  REQUIRE(player->properties.size() == 4);

  const auto* health{registry.FindType("game.Health")};
  REQUIRE(health);
  REQUIRE(player->properties.front().type.definition == health);
  REQUIRE(health->properties.size() == 4);

  using Literal = prism::PrimitiveValue;
  CHECK(
      std::get<std::uint64_t>(
          std::get<Literal>(health->properties[0].default_value)) ==
      std::numeric_limits<std::uint64_t>::max());
  CHECK(
      std::get<std::int64_t>(
          std::get<Literal>(health->properties[1].default_value)) ==
      std::numeric_limits<std::int64_t>::min());

  CHECK_FALSE(
      std::get<bool>(std::get<Literal>(health->properties[2].default_value)));
  CHECK(
      std::holds_alternative<std::monostate>(
          health->properties[3].default_value));

  const auto& items{player->properties[1].type};
  REQUIRE(items.arguments.size() == 2);
  CHECK(items.definition == registry.FindType("shared.Fixed"));

  REQUIRE(items.arguments[0].arguments.size() == 2);
  CHECK(
      items.arguments[0].arguments[0].definition ==
      registry.FindType("shared.Item"));

  REQUIRE(items.arguments[1].value);
  CHECK(std::get<std::uint64_t>(*items.arguments[1].value) == 3);

  const auto& point{std::get<Constructor>(player->properties[2].default_value)};
  REQUIRE(point.arguments.size() == 2);
  CHECK(std::get<float>(point.arguments[0]) == 0.5f);

  REQUIRE(player->FindProperty("count"));
  CHECK(
      std::get<const Constant*>(player->FindProperty("count")->default_value) ==
      registry.FindConstant("shared.Limit"));
}

TEST_CASE(
    "Prism rejects invalid schemas without partial results",
    "[prism][schema]") {
  auto document = nlohmann::json::parse(Generate(prism::Compile(R"(
    extern type Fixed<T, u8 N>;
    struct Bag { property Fixed<Item, 2> items; }
    struct Item { property u8 id = 1; }
  )")));

  auto& field = document["types"][0]["properties"][0];
  auto& id = document["types"][1]["properties"][0];

  SECTION("missing version") { document.erase("format_version"); }

  SECTION("constraints on a count") {
    field["type"]["arguments"][1]["constraints"]["min"] = 1;
  }

  SECTION("relationships inside item constraints") {
    field["type"]["arguments"][0] = {
        {"type", "u8"},
        {"constraints", {{"relations", nlohmann::json::array()}}}};
  }

  SECTION("invalid item constraint") {
    field["type"]["arguments"][0] = {
        {"type", "u8"}, {"constraints", {{"max_length", 3}}}};
  }
  SECTION("zero version") { document["format_version"] = 0; }
  SECTION("unknown version") { document["format_version"] = 2; }

  SECTION("malformed metadata key") {
    document["types"][0]["metadata"]["a..b"] = "c";
  }

  SECTION("non-string metadata") {
    document["types"][0]["metadata"]["editor.label"] = 3;
  }

  SECTION("metadata on an external type") {
    document["external_types"][0]["metadata"]["scene.component"] = "";
  }

  SECTION("invalid property metadata key") {
    id["metadata"]["editor..label"] = "ID";
  }

  SECTION("invalid alias") { id["alias"] = "bad.path"; }
  SECTION("redundant alias") { id["alias"] = "id"; }

  SECTION("alias collision") {
    auto other = id;
    other["name"] = "other";
    other["alias"] = "id";
    document["types"][1]["properties"].push_back(other);
  }

  SECTION("invalid presence flag") { id["required"] = 1; }

  SECTION("duplicate declaration") { document["types"][1]["name"] = "Bag"; }

  SECTION("duplicate property") {
    document["types"][0]["properties"].push_back(nlohmann::json(field));
  }

  SECTION("unresolved type") { id["type"] = "Missing"; }
  SECTION("invalid default") { id["default"] = 256; }

  SECTION("overlapping lower bounds") {
    id["constraints"] = {{"min", 0}, {"exclusive_min", 0}};
  }

  SECTION("overlapping upper bounds") {
    id["constraints"] = {{"max", 3}, {"exclusive_max", 3}};
  }

  SECTION("empty interval") { id["constraints"] = {{"exclusive_min", 255}}; }

  SECTION("invalid relationship reference") {
    id["constraints"]["relations"] = {
        {{"rule", "less_than"}, {"property", "missing"}}};
  }

  SECTION("message without a constraint value") {
    id["constraints"]["min"] = {{"message", "orphan"}};
  }

  SECTION("message with invalid key") {
    id["constraints"]["min"] = {
        {"value", 0}, {"message", "text"}, {"key", "bad key"}};
  }

  SECTION("empty message") {
    id["constraints"]["min"] = {{"value", 0}, {"message", ""}};
  }

  SECTION("unknown rule") { id["constraints"] = {{"minimum", 0}}; }
  SECTION("empty rules") { id["constraints"] = nlohmann::json::object(); }
  SECTION("wrong type") { id["constraints"] = {{"finite", true}}; }

  SECTION("impossible bound") { id["constraints"] = {{"max", 256}}; }
  SECTION("reversed range") {
    id["constraints"] = {{"min", 5}, {"max", 1}};
  }
  SECTION("default outside bounds") { id["constraints"] = {{"min", 2}}; }

  SECTION("unsized type") { field["constraints"] = {{"max_length", 3}}; }

  SECTION("byte limit on unsized type") {
    field["constraints"] = {{"max_length_bytes", 3}};
  }

  SECTION("negative byte limit") {
    document["external_types"][0]["sized"] = true;
    field["constraints"] = {{"max_length_bytes", -1}};
  }

  SECTION("impossible length") {
    document["external_types"][0]["sized"] = true;
    field["constraints"] = {{"nonempty", true}, {"max_length", 0}};
  }

  SECTION("invalid generic arity") { field["type"]["arguments"].erase(1); }

  SECTION("invalid generic argument") {
    field["type"]["arguments"][1]["value"] = -1;
  }

  SECTION("indirect cycle through generic") {
    id["type"] = "Bag";
    id.erase("default");
  }

  Registry registry{};
  std::string error{};

  const auto json{document.dump()};
  const Source sources[]{{"bad.schema.json", json}};
  CHECK_FALSE(registry.Load(sources, error));
  CHECK(error.find("bad.schema.json") != std::string::npos);
  CHECK_FALSE(registry.FindType("Bag"));
}

TEST_CASE(
    "Schema loading rejects malformed or mistyped guards", "[prism][schema]") {
  auto document = nlohmann::json::parse(Generate(prism::Compile(R"(
    struct Motor {
      @max(12)
      @when(active && slot == 1) @positive
      @when(active && slot == 1) @less_than(limit)
      property u8 speed = 0;
      property bool active = false;
      property u8 slot = 1;
      property u8 limit = 2;
    }
  )")));
  auto& fields{document["types"][0]["properties"]};
  auto& guards{fields[0]["constraints"]["when"]};
  REQUIRE(guards.size() == 1);
  auto& guard{guards[0]};
  auto& condition{guard["condition"]};
  auto& rules{guard["constraints"]};
  auto& operands{condition["all"]};
  std::string expected{};

  SECTION("missing property in a short-circuited branch") {
    operands[1]["property"] = "missing";
  }
  SECTION("self reference") { operands[1]["property"] = "speed"; }
  SECTION("out-of-range comparison") { operands[1]["equals"] = 256; }
  SECTION("mistyped comparison") { operands[0]["equals"] = 1; }
  SECTION("mixed group kinds") { condition["any"] = operands; }
  SECTION("empty group") { operands.clear(); }
  SECTION("invalid negation") { condition["negated"] = "false"; }
  SECTION("unknown rule") { rules["typo"] = true; }
  SECTION("invalid presence flag") { guard["required"] = false; }
  SECTION("nested guard") { rules["when"] = nlohmann::json::array(); }
  SECTION("conflicting bounds") { rules["exclusive_min"] = 12; }
  SECTION("duplicate unconditional bound") {
    rules["max"] = 12;
    expected = "duplicate unconditional numeric rule";
  }
  SECTION("contradictory property comparisons") {
    // The unconditional comparison must pass on its own.
    fields[3]["default"] = 0;
    expected = "contradictory property comparisons";
    fields[0]["constraints"]["relations"] = nlohmann::json::array(
        {{{"rule", "greater_equal"}, {"property", "limit"}}});
  }
  SECTION("contradictory comparisons in one guard") {
    expected = "contradictory property comparisons";
    rules["relations"].push_back(
        {{"rule", "greater_than"}, {"property", "limit"}});
  }
  SECTION("equivalent boolean spelling") {
    expected = "duplicate condition";
    // JSON brace initialization would wrap the object in an array.
    auto copy = guard;
    auto& flag{copy["condition"]["all"][0]};
    flag["equals"] = false;
    flag["negated"] = true;
    guards.push_back(copy);
  }
  SECTION("invalid default under active guard") { fields[1]["default"] = true; }
  SECTION("duplicate rule group") {
    expected = "duplicate condition";
    const auto copy = guard;
    guards.push_back(copy);
  }
  SECTION("malformed guarded comparison") {
    rules["relations"][0]["property"] = "missing";
  }

  const auto json{document.dump()};
  const Source sources[]{{"motor", json}};
  Registry registry{};
  std::string error{};
  CHECK_FALSE(registry.Load(sources, error));
  CHECK_FALSE(registry.FindType("Motor"));
  CHECK(error.find("Motor.speed") != std::string::npos);
  if (!expected.empty()) CHECK(error.find(expected) != std::string::npos);
}

TEST_CASE("Prism requires explicit acyclic imports", "[prism][schema]") {
  auto first = nlohmann::json::parse(Generate(
      prism::Compile("namespace a; struct A { property u32 field; }")));
  auto second = nlohmann::json::parse(
      Generate(prism::Compile("namespace b; struct B {}")));

  first["types"][0]["properties"][0]["type"] = "b.B";

  Registry registry{};
  std::string error{};

  const auto load{[&]() {
    const auto a{first.dump()};
    const auto b{second.dump()};
    const Source sources[]{{"a", a}, {"b", b}};
    return registry.Load(sources, error);
  }};

  CHECK_FALSE(load());
  CHECK(error.find("missing import") != std::string::npos);

  first["imports"].push_back({{"name", "b.B"}, {"kind", "struct"}});
  REQUIRE(load());

  second["imports"].push_back({{"name", "a.A"}, {"kind", "struct"}});
  CHECK_FALSE(load());
  CHECK(error.find("cyclic schema imports") != std::string::npos);
}
}  // namespace
