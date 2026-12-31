#include <string>

#include "json_schema_codegen.hpp"

#include "catch2/catch_all.hpp"

TEST_CASE("json schema generator emits flat object structs") {
  auto const schema = R"({
    "type": "object",
    "properties": {
      "name": { "type": "string" },
      "count": { "type": "integer" },
      "enabled": { "type": "boolean" }
    },
    "required": ["name", "count"]
  })";

  auto generated =
    glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "AppConfig"});

  REQUIRE(generated.has_value());
  REQUIRE(generated->find("struct AppConfig") != std::string::npos);
  REQUIRE(generated->find("std::string name{};") != std::string::npos);
  REQUIRE(generated->find("std::int64_t count{};") != std::string::npos);
  REQUIRE(generated->find("std::optional<bool> enabled{};") != std::string::npos);
  REQUIRE(generated->find("\"enabled\", &AppConfig::enabled") != std::string::npos);
}

TEST_CASE("json schema generator resolves refs and arrays") {
  auto const schema = R"({
    "type": "object",
    "properties": {
      "users": {
        "type": "array",
        "items": { "$ref": "#/$defs/user" }
      }
    },
    "required": ["users"],
    "$defs": {
      "user": {
        "type": "object",
        "properties": {
          "id": { "type": "integer" },
          "name": { "type": "string" }
        },
        "required": ["id", "name"]
      }
    }
  })";

  auto generated =
    glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "Directory"});

  REQUIRE(generated.has_value());
  REQUIRE(generated->find("struct User") != std::string::npos);
  REQUIRE(generated->find("std::vector<User> users{};") != std::string::npos);
  REQUIRE(generated->find("\"users\", &Directory::users") != std::string::npos);
}

TEST_CASE("json schema generator rejects unsupported unions") {
  auto const schema = R"({
    "type": "object",
    "properties": {
      "value": {
        "type": ["string", "integer"]
      }
    }
  })";

  auto generated =
    glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "UnionExample"});

  REQUIRE_FALSE(generated.has_value());
  REQUIRE(generated.error().find("union types other than nullable are not supported") != std::string::npos);
}

TEST_CASE("json schema generator supports root ref and nullable root object") {
  {
    auto const schema = R"({
      "$ref": "#/$defs/Root",
      "$defs": {
        "Root": {
          "type": "object",
          "properties": { "name": { "type": "string" } },
          "required": ["name"]
        }
      }
    })";
    auto generated = glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "Ignored"});
    REQUIRE(generated.has_value());
    REQUIRE(generated->find("struct Root") != std::string::npos);
  }
  {
    auto const schema = R"({
      "type": ["object", "null"],
      "properties": { "name": { "type": "string" } }
    })";
    auto generated = glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "NullableRoot"});
    REQUIRE(generated.has_value());
    REQUIRE(generated->find("struct NullableRoot") != std::string::npos);
  }
}

TEST_CASE("json schema generator rejects recursive refs without hanging") {
  {
    auto const schema = R"({ "$ref": "#" })";
    auto generated = glz_util::schema_codegen::generate_structs_from_json_schema(schema);
    REQUIRE_FALSE(generated.has_value());
    REQUIRE(generated.error().find("recursive") != std::string::npos);
  }
  {
    auto const schema = R"({
      "type": "object",
      "properties": {
        "children": { "type": "array", "items": { "$ref": "#" } }
      }
    })";
    auto generated = glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "Node"});
    REQUIRE_FALSE(generated.has_value());
    REQUIRE(generated.error().find("recursive") != std::string::npos);
  }
  {
    auto const schema = R"({
      "$ref": "#/$defs/A",
      "$defs": {
        "A": { "$ref": "#/$defs/B" },
        "B": { "$ref": "#/$defs/A" }
      }
    })";
    auto generated = glz_util::schema_codegen::generate_structs_from_json_schema(schema);
    REQUIRE_FALSE(generated.has_value());
    REQUIRE(generated.error().find("recursive") != std::string::npos);
  }
}

TEST_CASE("json schema generator escapes property names and handles type name T") {
  auto const schema = R"({
    "type": "object",
    "properties": {
      "a\"b\\c": { "type": "string" },
      "ctrl\u0001x": { "type": "string" }
    }
  })";

  auto generated = glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "T"});

  REQUIRE(generated.has_value());
  REQUIRE(generated->find("struct T") != std::string::npos);
  REQUIRE(generated->find("using T =") == std::string::npos);
  REQUIRE(generated->find(R"("a\"b\\c", &T::a_b_c)") != std::string::npos);
  REQUIRE(generated->find(R"("ctrl\001x", &T::ctrl_x)") != std::string::npos);
}

TEST_CASE("json schema generator infers enum type from all values") {
  {
    auto const schema = R"({
      "type": "object",
      "properties": {
        "kind": { "enum": [null, "a", "b"] }
      },
      "required": ["kind"]
    })";
    auto generated = glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "EnumExample"});
    REQUIRE(generated.has_value());
    REQUIRE(generated->find("std::optional<std::string> kind{};") != std::string::npos);
  }
  {
    auto const schema = R"({
      "type": "object",
      "properties": {
        "kind": { "enum": ["a", 123] }
      }
    })";
    auto generated = glz_util::schema_codegen::generate_structs_from_json_schema(schema, {.root_name = "EnumExample"});
    REQUIRE_FALSE(generated.has_value());
    REQUIRE(generated.error().find("unsupported `enum` value type") != std::string::npos);
  }
}
