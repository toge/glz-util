#include <array>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

#include "glaze/glaze.hpp"

#if __has_include("glz-util/diff.hpp")
#include "glz-util/diff.hpp"
#define GLZ_UTIL_HAS_DIFF_HPP 1
#else
#define GLZ_UTIL_HAS_DIFF_HPP 0
#endif

#include "catch2/catch_all.hpp"

struct diff_test_struct {
  int                number = 0;
  std::string        message{};
  std::optional<int> retry{};
  std::vector<int>   values{};
};

template <>
struct glz::meta<diff_test_struct> {
  using T = diff_test_struct;

  static constexpr auto value = glz::object(
    "NUMBER", &T::number,
    "MESSAGE", &T::message,
    "RETRY", &T::retry,
    "VALUES", &T::values
  );
};

TEST_CASE("glaze diff header exists") {
  REQUIRE(GLZ_UTIL_HAS_DIFF_HPP == 1);
}

#if GLZ_UTIL_HAS_DIFF_HPP

TEST_CASE("glaze diff returns empty vector when all fields match") {
  auto const before = diff_test_struct{.number = 1, .message = "same", .retry = 5, .values = {1, 2}};
  auto const after = diff_test_struct{.number = 1, .message = "same", .retry = 5, .values = {1, 2}};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.empty());
}

TEST_CASE("glaze diff returns one entry for one changed field") {
  auto const before = diff_test_struct{.number = 30, .message = "localhost", .retry = 1, .values = {1, 2}};
  auto const after = diff_test_struct{.number = 60, .message = "localhost", .retry = 1, .values = {1, 2}};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 1);
  REQUIRE(diffs[0].key == "NUMBER");
  REQUIRE(diffs[0].before == "30");
  REQUIRE(diffs[0].after == "60");
}

TEST_CASE("glaze diff returns all changed fields in reflected order") {
  auto const before = diff_test_struct{.number = 1, .message = "old", .retry = std::nullopt, .values = {1, 2}};
  auto const after = diff_test_struct{.number = 2, .message = "new", .retry = 7, .values = {3, 4, 5}};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 4);
  REQUIRE(diffs[0].key == "NUMBER");
  REQUIRE(diffs[0].before == "1");
  REQUIRE(diffs[0].after == "2");
  REQUIRE(diffs[1].key == "MESSAGE");
  REQUIRE(diffs[1].before == "\"old\"");
  REQUIRE(diffs[1].after == "\"new\"");
  REQUIRE(diffs[2].key == "RETRY");
  REQUIRE(diffs[2].before == "null");
  REQUIRE(diffs[2].after == "7");
  REQUIRE(diffs[3].key == "VALUES");
  REQUIRE(diffs[3].before == "[1,2]");
  REQUIRE(diffs[3].after == "[3,4,5]");
}

TEST_CASE("glaze diff detects optional field changes") {
  auto const before = diff_test_struct{.number = 1, .message = "same", .retry = std::nullopt, .values = {1}};
  auto const after = diff_test_struct{.number = 1, .message = "same", .retry = 42, .values = {1}};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 1);
  REQUIRE(diffs[0].key == "RETRY");
  REQUIRE(diffs[0].before == "null");
  REQUIRE(diffs[0].after == "42");
}

TEST_CASE("glaze diff detects vector field changes") {
  auto const before = diff_test_struct{.number = 1, .message = "same", .retry = 2, .values = {1, 2, 3}};
  auto const after = diff_test_struct{.number = 1, .message = "same", .retry = 2, .values = {1, 2, 4}};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 1);
  REQUIRE(diffs[0].key == "VALUES");
  REQUIRE(diffs[0].before == "[1,2,3]");
  REQUIRE(diffs[0].after == "[1,2,4]");
}

TEST_CASE("glaze diff field diff list can be written as json") {
  auto const diffs = std::vector<glz_util::FieldDiff>{
    {.key = "NUMBER", .before = "1", .after = "2"},
    {.key = "MESSAGE", .before = "\"old\"", .after = "\"new\""}
  };

  auto output = std::string{};
  auto const ec = glz::write_json(diffs, output);

  REQUIRE_FALSE(ec);
  REQUIRE(output == R"([{"key":"NUMBER","before":"1","after":"2"},{"key":"MESSAGE","before":"\"old\"","after":"\"new\""}])");
}

struct diff_unordered_struct {
  std::unordered_map<int, int> values{};
};

template <>
struct glz::meta<diff_unordered_struct> {
  using T = diff_unordered_struct;
  static constexpr auto value = glz::object("values", &T::values);
};

TEST_CASE("glaze diff ignores unordered_map iteration order") {
  auto before = diff_unordered_struct{};
  auto after = diff_unordered_struct{};
  for (int i = 0; i < 100; ++i) {
    before.values.emplace(i, i * 2);
    after.values.emplace(99 - i, (99 - i) * 2);
  }

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.empty());
}

struct diff_optional_float_struct {
  std::optional<double> value{};
};

template <>
struct glz::meta<diff_optional_float_struct> {
  using T = diff_optional_float_struct;
  static constexpr auto value = glz::object("value", &T::value);
};

TEST_CASE("glaze diff detects signed zero change inside optional") {
  auto const before = diff_optional_float_struct{.value = -0.0};
  auto const after = diff_optional_float_struct{.value = 0.0};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 1);
}

struct diff_nested_float_struct {
  double value = 0.0;

  bool operator==(diff_nested_float_struct const&) const = default;
};

struct diff_composite_float_struct {
  std::array<double, 1>        array{};
  std::map<std::string, double> map{};
  diff_nested_float_struct     nested{};
};

template <>
struct glz::meta<diff_nested_float_struct> {
  using T = diff_nested_float_struct;
  static constexpr auto value = glz::object("value", &T::value);
};

template <>
struct glz::meta<diff_composite_float_struct> {
  using T = diff_composite_float_struct;
  static constexpr auto value = glz::object(
    "array", &T::array,
    "map", &T::map,
    "nested", &T::nested
  );
};

TEST_CASE("glaze diff detects signed zero inside compound and nested fields") {
  auto const before = diff_composite_float_struct{
    .array = {-0.0},
    .map = {{"k", -0.0}},
    .nested = {.value = -0.0},
  };
  auto const after = diff_composite_float_struct{
    .array = {0.0},
    .map = {{"k", 0.0}},
    .nested = {.value = 0.0},
  };

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 3);
  REQUIRE(diffs[0].key == "array");
  REQUIRE(diffs[1].key == "map");
  REQUIRE(diffs[2].key == "nested");
}

struct diff_unordered_float_struct {
  std::unordered_map<std::string, double> values{};
};

template <>
struct glz::meta<diff_unordered_float_struct> {
  using T = diff_unordered_float_struct;
  static constexpr auto value = glz::object("values", &T::values);
};

TEST_CASE("glaze diff keeps unordered float maps order-insensitive") {
  auto before = diff_unordered_float_struct{};
  auto after = diff_unordered_float_struct{};
  for (int i = 0; i < 50; ++i) {
    before.values.emplace("k" + std::to_string(i), i * 0.5);
    after.values.emplace("k" + std::to_string(49 - i), (49 - i) * 0.5);
  }

  auto const equal_diffs = glz_util::diff_members(before, after);
  REQUIRE(equal_diffs.empty());

  before.values["k0"] = -0.0;
  after.values["k0"] = 0.0;
  auto const zero_diffs = glz_util::diff_members(before, after);
  REQUIRE(zero_diffs.size() == 1);
  REQUIRE(zero_diffs[0].key == "values");
}

struct diff_variant_deque_struct {
  std::variant<int, double> variant{};
  std::deque<double>        deque{};
};

template <>
struct glz::meta<diff_variant_deque_struct> {
  using T = diff_variant_deque_struct;
  static constexpr auto value = glz::object(
    "variant", &T::variant,
    "deque", &T::deque
  );
};

TEST_CASE("glaze diff detects signed zero in variant and deque") {
  auto const before = diff_variant_deque_struct{.variant = -0.0, .deque = {-0.0}};
  auto const after = diff_variant_deque_struct{.variant = 0.0, .deque = {0.0}};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 2);
  REQUIRE(diffs[0].key == "variant");
  REQUIRE(diffs[1].key == "deque");
}

struct diff_recursive_struct {
  int                              id = 0;
  double                           weight = 0.0;
  std::vector<diff_recursive_struct> children{};

  bool operator==(diff_recursive_struct const&) const = default;
};

template <>
struct glz::meta<diff_recursive_struct> {
  using T = diff_recursive_struct;
  static constexpr auto value = glz::object(
    "id", &T::id,
    "weight", &T::weight,
    "children", &T::children
  );
};

TEST_CASE("glaze diff supports recursive reflected structs") {
  auto const before = diff_recursive_struct{.id = 1, .weight = -0.0, .children = {{.id = 2, .weight = 1.0}}};
  auto const after = diff_recursive_struct{.id = 1, .weight = 0.0, .children = {{.id = 2, .weight = 1.0}}};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 1);
  REQUIRE(diffs[0].key == "weight");
}

struct diff_tuple_struct {
  std::tuple<int, double> value{};
};

template <>
struct glz::meta<diff_tuple_struct> {
  using T = diff_tuple_struct;
  static constexpr auto value = glz::object("value", &T::value);
};

TEST_CASE("glaze diff detects signed zero inside tuple") {
  auto const before = diff_tuple_struct{.value = {1, -0.0}};
  auto const after = diff_tuple_struct{.value = {1, 0.0}};

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 1);
  REQUIRE(diffs[0].key == "value");
}

struct diff_duplicate_variant_struct {
  std::variant<double, double> value{std::in_place_index<0>, 0.0};
};

template <>
struct glz::meta<diff_duplicate_variant_struct> {
  using T = diff_duplicate_variant_struct;
  static constexpr auto value = glz::object("value", &T::value);
};

TEST_CASE("glaze diff handles variant with duplicate alternative types") {
  auto before = diff_duplicate_variant_struct{};
  auto after = diff_duplicate_variant_struct{};
  before.value.emplace<0>(-0.0);
  after.value.emplace<0>(0.0);

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 1);
  REQUIRE(diffs[0].key == "value");
}

struct diff_multimap_struct {
  std::unordered_multimap<std::string, double> values{};
};

template <>
struct glz::meta<diff_multimap_struct> {
  using T = diff_multimap_struct;
  static constexpr auto value = glz::object("values", &T::values);
};

TEST_CASE("glaze diff handles unordered multimap multiplicities") {
  auto before = diff_multimap_struct{};
  before.values.emplace("k", 1.0);
  before.values.emplace("k", 2.0);
  auto after = diff_multimap_struct{};
  after.values.emplace("k", 1.0);
  after.values.emplace("k", 1.0);

  auto const diffs = glz_util::diff_members(before, after);

  REQUIRE(diffs.size() == 1);
  REQUIRE(diffs[0].key == "values");
}

#endif
