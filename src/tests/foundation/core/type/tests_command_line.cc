// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/command_line/command_line.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

TEST_CASE("Command line parses flags and values", "[comet][command_line]") {
  const char* argv[]{"tool", "--force", "--assets", "some assets",
                     "--resources=compiled"};

  comet::command_line::Option options[]{{.name = "force", .takes_value = false},
                                        {"assets", true},
                                        {
                                            "resources",
                                            true,
                                        }};

  const char* error{nullptr};
  REQUIRE(comet::command_line::Parse(5, argv, options, 3, &error) ==
          comet::command_line::ParseResult::Success);

  REQUIRE(error == nullptr);

  REQUIRE(options[0].is_present);
  REQUIRE(options[1].is_present);

  REQUIRE(std::string_view{options[1].value} == "some assets");
  REQUIRE(std::string_view{options[2].value} == "compiled");

  REQUIRE(comet::command_line::Parse(1, argv, options, 3) ==
          comet::command_line::ParseResult::Success);

  REQUIRE_FALSE(options[0].is_present);
  REQUIRE_FALSE(options[1].is_present);
  REQUIRE_FALSE(options[2].is_present);
}

TEST_CASE("Command line rejects malformed options", "[comet][command_line]") {
  using comet::command_line::Option;
  using comet::command_line::Parse;
  using comet::command_line::ParseResult;

  Option options[]{{.name = "force", .takes_value = false},
                   {
                       "assets",
                       true,
                   }};

  const char* unknown[]{"tool", "--unknown"};
  REQUIRE(Parse(2, unknown, options, 2) == ParseResult::UnknownOption);

  const char* missing[]{"tool", "--assets"};
  REQUIRE(Parse(2, missing, options, 2) == ParseResult::MissingValue);

  const char* unexpected[]{"tool", "--force=yes"};
  REQUIRE(Parse(2, unexpected, options, 2) == ParseResult::UnexpectedValue);

  const char* duplicate[]{"tool", "--force", "--force"};
  REQUIRE(Parse(3, duplicate, options, 2) == ParseResult::DuplicateOption);

  const char* empty[]{"tool", "--assets="};
  REQUIRE(Parse(2, empty, options, 2) == ParseResult::MissingValue);
}

TEST_CASE("Command line parses short options", "[comet][command_line]") {
  using comet::command_line::Option;
  using comet::command_line::Parse;
  using comet::command_line::ParseResult;

  Option options[]{
      {
          .name = "help",
          .takes_value = false,
          .is_present = false,
          .value = nullptr,
          .short_name = 'h',
      },
      {
          .name = "force",
          .takes_value = false,
          .is_present = false,
          .value = nullptr,
          .short_name = 'f',
      },
      {
          .name = "assets",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'a',
      },
      {
          .name = "resources",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'r',
      },
  };

  const char* argv[]{"tool", "-h",           "-f",
                     "-a",   "asset folder", "-r=resource folder"};
  REQUIRE(Parse(6, argv, options, 4) == ParseResult::Success);

  REQUIRE(options[0].is_present);
  REQUIRE(options[1].is_present);

  REQUIRE(std::string_view{options[2].value} == "asset folder");
  REQUIRE(std::string_view{options[3].value} == "resource folder");

  const char* repeated[]{"tool", "-f", "--force"};
  REQUIRE(Parse(3, repeated, options, 4) == ParseResult::DuplicateOption);

  const char* combined[]{"tool", "-hf"};
  REQUIRE(Parse(2, combined, options, 4) == ParseResult::InvalidArgument);

  const char* missing[]{"tool", "-a"};
  REQUIRE(Parse(2, missing, options, 4) == ParseResult::MissingValue);

  const char* unexpected[]{"tool", "-f=yes"};
  REQUIRE(Parse(2, unexpected, options, 4) == ParseResult::UnexpectedValue);
}

TEST_CASE("Command line accepts negative numbers and preserves literal values",
          "[comet][command_line]") {
  using comet::command_line::Option;
  using comet::command_line::Parse;
  using comet::command_line::ParseResult;

  Option options[]{
      {
          .name = "value",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'v',
      },
      {
          .name = "force",
          .takes_value = false,
          .is_present = false,
          .value = nullptr,
          .short_name = 'f',
      },
      {
          .name = "seven",
          .takes_value = false,
          .is_present = false,
          .value = nullptr,
          .short_name = '7',
      },
  };

  for (const auto* value : {"-4", "-42", "-.5", "-1.25e-3", "-1e9999"}) {
    const char* argv[]{"tool", "--value", value, "--force"};
    REQUIRE(Parse(4, argv, options, 3) == ParseResult::Success);
    REQUIRE(std::string_view{options[0].value} == value);
    REQUIRE(options[1].is_present);
  }

  for (const auto* value : {"-f", "--force", "-7", "-42tail", "-1e", "-."}) {
    const char* argv[]{"tool", "-v", value};
    REQUIRE(Parse(3, argv, options, 3) == ParseResult::MissingValue);
  }

  for (const auto* arg : {"--value=YQ==", "--value=-foo", "--value=-7"}) {
    const char* argv[]{"tool", arg};
    REQUIRE(Parse(2, argv, options, 3) == ParseResult::Success);
    REQUIRE(std::string_view{options[0].value} ==
            std::string_view{arg}.substr(std::string_view{"--value="}.size()));
  }

  const char* short_argv[]{"tool", "-v", "-42", "-7"};
  REQUIRE(Parse(4, short_argv, options, 3) == ParseResult::Success);
  REQUIRE(std::string_view{options[0].value} == "-42");
  REQUIRE(options[2].is_present);
}
