#include "catch2/catch_all.hpp"

#include "glaze/glaze.hpp"

#include <optional>

#if __has_include("tsl/htrie_map.h")
#include "tsl/htrie_map.h"
#include "glz-util/tsl-hat-trie.hpp"
#endif

TEST_CASE("glaze wrapper for tss::httrie_map") {
#if __has_include("tsl/htrie_map.h")
  std::string buffer{};
  {
    auto target = tsl::htrie_map<char, std::string>{};
    target["1"] = "A";
    target["2"] = "B";
    target["3"] = "C";
    target["4"] = "D";
    target["5"] = "E";
    target["6"] = "F";
    target["7"] = "G";
    target["8"] = "H";
    auto const ec = glz::write_json(target, buffer);
    REQUIRE(!ec);
  }

  for (auto const& v : {"A", "B", "C", "D", "E", "F", "G", "H"}) {
    REQUIRE(buffer.find(std::string("\"") + v + "\"") != std::string::npos);
  }
  REQUIRE(buffer.front() == '[');
  REQUIRE(buffer.back() == ']');

  {
    auto test = glz_util::htrie_map_wrapper<char, std::string>{};
    REQUIRE(test.raw().empty());
  }

  {
    auto target = glz_util::htrie_map_wrapper<char, std::string>{};

    auto buffer = R"({"123":"hello","987":"world"})";

    auto const ec = glz::read_json(target, buffer);
    REQUIRE(!ec);

    auto const& target2 = target.raw();

    REQUIRE(target2.at("123") == "hello");
    REQUIRE(target2.at("987") == "world");

    auto output = std::string{};
    auto const write_ec = glz::write_json(target, output);
    REQUIRE(!write_ec);
    REQUIRE(output.find("\"123\":\"hello\"") != std::string::npos);
    REQUIRE(output.find("\"987\":\"world\"") != std::string::npos);
  }
#endif
}

TEST_CASE("glaze wrapper for tsl::htrie_set") {
#if __has_include("tsl/htrie_set.h")
  {
    auto target = glz_util::htrie_set_wrapper<char>{};
    REQUIRE(target.raw().empty());
  }

  {
    auto target = glz_util::htrie_set_wrapper<char>{};
    auto buffer = R"(["123","987"])";

    auto const ec = glz::read_json(target, buffer);

    REQUIRE(!ec);

    auto const& raw = target.raw();

    REQUIRE(raw.count("123") == 1);
    REQUIRE(raw.count("987") == 1);

    auto output = std::string{};
    auto const write_ec = glz::write_json(target, output);
    REQUIRE(!write_ec);
    REQUIRE(output.find("\"123\"") != std::string::npos);
    REQUIRE(output.find("\"987\"") != std::string::npos);
  }
#endif
}

TEST_CASE("glaze wrapper write_json for htrie map") {
#if __has_include("tsl/htrie_map.h")
  auto target = glz_util::htrie_map_wrapper<char, std::string>{};
  target.raw().insert_ks("123", 3, std::string{"hello"});
  target.raw().insert_ks("987", 3, std::string{"world"});

  auto output = std::string{};
  auto const ec = glz::write_json(target, output);
  REQUIRE(!ec);
  REQUIRE(output.find("\"123\":\"hello\"") != std::string::npos);
  REQUIRE(output.find("\"987\":\"world\"") != std::string::npos);

  output.clear();
  auto const pretty_ec = glz::write<glz::opts{.prettify = true}>(target, output);
  REQUIRE(!pretty_ec);
  REQUIRE(output.starts_with("{\n"));
  REQUIRE(output.ends_with("\n}"));
#endif
}

TEST_CASE("glaze wrapper write_json for htrie map skips all null values cleanly") {
#if __has_include("tsl/htrie_map.h")
  auto target = glz_util::htrie_map_wrapper<char, std::optional<int>>{};
  target.raw().insert_ks("a", 1, std::optional<int>{});

  auto output = std::string{};
  auto const ec = glz::write<glz::opts{.skip_null_members = true, .prettify = true}>(target, output);
  REQUIRE(!ec);
  REQUIRE(output == "{}");
#endif
}
