#ifndef GLZ_UTIL_ARGS_HPP
#define GLZ_UTIL_ARGS_HPP

#include <array>
#include <charconv>
#include <concepts>
#include <expected>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

#include "glaze/glaze.hpp"
#include "glz-util/internal/json_escape.hpp"

namespace glz_util {

/**
 * @brief Discriminates command-line parsing failures from help-mode requests.
 */
enum class ArgsErrorKind {
  parse_error,
  help_requested,
};

/**
 * @brief Represents either a parse error or a help-mode request from from_args().
 */
struct ArgsError {
  ArgsErrorKind kind = ArgsErrorKind::parse_error;
  std::string   message{};

  /**
   * @brief Returns true when the caller should switch to help-mode handling.
   * @return True if help was requested with --help or -h, otherwise false.
   */
  [[nodiscard]] auto is_help_requested() const -> bool {
    return kind == ArgsErrorKind::help_requested;
  }
};

namespace args_internal {

using internal::append_json_escaped;

inline auto make_parse_error_message(std::string_view field_name, std::string_view value, std::string_view detail)
  -> std::string {
  auto message = std::string{};
  message.reserve(field_name.size() + value.size() + detail.size() + 48);
  message.append("{\"key\":\"");
  append_json_escaped(message, field_name);
  message.append("\",\"value\":\"");
  append_json_escaped(message, value);
  message.append("\",\"detail\":\"");
  append_json_escaped(message, detail);
  message.append("\"}");
  return message;
}

inline auto make_parse_error(std::string_view field_name, std::string_view value, std::string_view detail)
  -> ArgsError {
  return ArgsError{
    .kind = ArgsErrorKind::parse_error,
    .message = make_parse_error_message(field_name, value, detail),
  };
}

inline auto make_from_chars_error(std::string_view field_name, std::string_view value, std::errc ec) -> ArgsError {
  return make_parse_error(field_name, value, std::make_error_code(ec).message());
}

inline auto make_from_chars_trailing_characters_error(std::string_view field_name, std::string_view value)
  -> ArgsError {
  return make_parse_error(field_name, value, "input contains trailing characters");
}

inline auto make_help_requested_error() -> ArgsError {
  return ArgsError{
    .kind = ArgsErrorKind::help_requested,
    .message = "help requested",
  };
}

inline auto ascii_lower(char c) -> char {
  if (c >= 'A' && c <= 'Z') {
    return static_cast<char>(c - 'A' + 'a');
  }
  return c;
}

inline auto equals_case_insensitive(std::string_view lhs, std::string_view rhs) -> bool {
  if (lhs.size() != rhs.size()) {
    return false;
  }

  for (auto const i : std::views::iota(std::size_t{0}, lhs.size())) {
    if (ascii_lower(lhs[i]) != ascii_lower(rhs[i])) {
      return false;
    }
  }

  return true;
}

inline auto parse_option(std::string_view arg)
  -> std::optional<std::pair<std::string_view, std::optional<std::string_view>>> {
  auto option = std::string_view{};
  if (arg.starts_with("--")) {
    option = arg.substr(2);
  } else if (arg.starts_with('-')) {
    option = arg.substr(1);
  } else {
    return std::nullopt;
  }

  if (option.empty()) {
    return std::nullopt;
  }

  if (auto const pos = option.find('='); pos != std::string_view::npos) {
    return std::pair{option.substr(0, pos), std::optional{option.substr(pos + 1)}};
  }

  return std::pair{option, std::optional<std::string_view>{}};
}

template <typename T, std::size_t IDX>
auto get_field(T& result) -> decltype(auto) {
  if constexpr (glz::reflectable<T>) {
    return glz::get<IDX>(glz::to_tie(result));
  } else {
    auto& member = glz::get<IDX>(glz::reflect<T>::values);
    return glz::get_member(result, member);
  }
}

template <typename T, std::size_t IDX = 0>
auto find_field_index(std::string_view key) -> std::optional<std::size_t> {
  if constexpr (IDX < glz::reflect<T>::size) {
    auto const field_name = glz::reflect<T>::keys[IDX];
    auto const field_name_sv = std::string_view{field_name.data(), field_name.size()};
    if (equals_case_insensitive(field_name_sv, key)) {
      return IDX;
    }
    return find_field_index<T, IDX + 1>(key);
  }

  return std::nullopt;
}

template <typename T, std::size_t IDX = 0>
auto field_key(std::size_t index) -> std::string_view {
  if constexpr (IDX < glz::reflect<T>::size) {
    if (index == IDX) {
      auto const field_name = glz::reflect<T>::keys[IDX];
      return std::string_view{field_name.data(), field_name.size()};
    }
    return field_key<T, IDX + 1>(index);
  }

  return {};
}

template <typename T, std::size_t IDX = 0>
auto is_bool_field(std::size_t index) -> bool {
  if constexpr (IDX < glz::reflect<T>::size) {
    if (index == IDX) {
      using field_type = std::remove_cvref_t<decltype(get_field<T, IDX>(std::declval<T&>()))>;
      return std::same_as<field_type, bool>;
    }
    return is_bool_field<T, IDX + 1>(index);
  }

  return false;
}

template <typename T>
auto is_known_option(std::string_view arg) -> bool {
  if (auto const option = parse_option(arg)) {
    return find_field_index<T>(option->first).has_value();
  }

  return false;
}

template <typename T>
struct collect_result {
  std::array<std::optional<std::string_view>, glz::reflect<T>::size> values{};
  std::optional<ArgsError>                                            error{};
  bool                                                                help_requested = false;
};

template <typename T>
auto collect_values(int argc, char const* const* argv) -> collect_result<T> {
  auto result = collect_result<T>{};

  if (argc <= 1 || argv == nullptr) {
    return result;
  }

  bool options_ended = false;
  for (auto i = 1; i < argc; ++i) {
    if (argv[i] == nullptr) {
      continue;
    }

    auto const current = std::string_view{argv[i]};
    if (!options_ended && current == "--") {
      options_ended = true;
      continue;
    }
    if (options_ended) {
      continue;
    }

    if (current == "--help" || current == "-h") {
      result.help_requested = true;
      return result;
    }

    auto const option = parse_option(current);
    if (!option) {
      continue;
    }

    auto const field_index = find_field_index<T>(option->first);
    if (!field_index) {
      continue;
    }

    if (option->second) {
      result.values[*field_index] = *option->second;
      continue;
    }

    if (is_bool_field<T>(*field_index)) {
      if (i + 1 < argc && argv[i + 1] != nullptr) {
        auto const next = std::string_view{argv[i + 1]};
        if (equals_case_insensitive(next, "true") || equals_case_insensitive(next, "false")) {
          result.values[*field_index] = next;
          ++i;
          continue;
        }
      }
      result.values[*field_index] = "true";
      continue;
    }

    if (i + 1 >= argc || argv[i + 1] == nullptr) {
      if (!result.error) {
        result.error = make_parse_error(field_key<T>(*field_index), "", "missing value");
      }
      continue;
    }

    auto const next = std::string_view{argv[i + 1]};
    // next が既知のオプション名と一致する場合、その値として消費せず値欠落をエラーにする。
    if (next == "--" || is_known_option<T>(next)) {
      if (!result.error) {
        result.error = make_parse_error(field_key<T>(*field_index), "", "missing value");
      }
      continue;
    }

    result.values[*field_index] = next;
    ++i;
  }

  return result;
}

template <typename T>
concept from_chars_readable = requires(char const* first, char const* last, T& value) {
  std::from_chars(first, last, value);
};

template <typename Value>
auto parse_plain_value(std::string_view field_name, std::string_view raw, Value& value)
  -> std::expected<void, ArgsError> {
  if constexpr (std::is_convertible_v<decltype(value), std::string>) {
    value = raw;
    return {};
  } else if constexpr (from_chars_readable<std::remove_cvref_t<Value>>) {
    auto const first = raw.data();
    auto const last = first + raw.size();
    auto const [ptr, ec] = std::from_chars(first, last, value);
    if (ec != std::errc{}) {
      return std::unexpected(make_from_chars_error(field_name, raw, ec));
    }
    if (ptr != last) {
      return std::unexpected(make_from_chars_trailing_characters_error(field_name, raw));
    }
    return {};
  } else {
    if (auto const ec = glz::read<glz::opts{}>(value, raw); ec) {
      return std::unexpected(make_parse_error(field_name, raw, glz::format_error(ec, raw)));
    }
    return {};
  }
}

template <glz::opts Opts, typename Value>
auto parse_opts_value(std::string_view field_name, std::string_view raw, Value& value)
  -> std::expected<void, ArgsError> {
  if constexpr (std::is_convertible_v<decltype(value), std::string>) {
    if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') {
      if (auto const ec = glz::read<Opts>(value, raw); ec) {
        return std::unexpected(make_parse_error(field_name, raw, glz::format_error(ec, raw)));
      }
    } else {
      value = raw;
    }
  } else {
    if (auto const ec = glz::read<Opts>(value, raw); ec) {
      return std::unexpected(make_parse_error(field_name, raw, glz::format_error(ec, raw)));
    }
  }

  return {};
}

template <typename T, std::size_t IDX>
auto apply_values(T& result, std::array<std::optional<std::string_view>, glz::reflect<T>::size> const& values)
  -> std::expected<void, ArgsError> {
  if constexpr (IDX < glz::reflect<T>::size) {
    if (values[IDX]) {
      auto const field_name = glz::reflect<T>::keys[IDX];
      auto const field_name_sv = std::string_view{field_name.data(), field_name.size()};
      auto& value = get_field<T, IDX>(result);
      if (auto status = parse_plain_value(field_name_sv, *values[IDX], value); !status) {
        return std::unexpected(std::move(status.error()));
      }
    }

    return apply_values<T, IDX + 1>(result, values);
  }

  return {};
}

template <glz::opts Opts, typename T, std::size_t IDX>
auto apply_values(T& result, std::array<std::optional<std::string_view>, glz::reflect<T>::size> const& values)
  -> std::expected<void, ArgsError> {
  if constexpr (IDX < glz::reflect<T>::size) {
    if (values[IDX]) {
      auto const field_name = glz::reflect<T>::keys[IDX];
      auto const field_name_sv = std::string_view{field_name.data(), field_name.size()};
      auto& value = get_field<T, IDX>(result);
      if (auto status = parse_opts_value<Opts>(field_name_sv, *values[IDX], value); !status) {
        return std::unexpected(std::move(status.error()));
      }
    }

    return apply_values<Opts, T, IDX + 1>(result, values);
  }

  return {};
}

}

/**
 * @brief Parse a reflected Glaze object from argc/argv.
 * @param argc Argument count received by main.
 * @param argv Argument vector received by main.
 * @return Parsed object on success, or an ArgsError describing help mode or the first parse failure.
 */
template <typename T>
auto from_args(int argc, char const* const* argv) -> std::expected<T, ArgsError> {
  auto collected = args_internal::collect_values<T>(argc, argv);
  if (collected.help_requested) {
    return std::unexpected(args_internal::make_help_requested_error());
  }
  if (collected.error) {
    return std::unexpected(std::move(*collected.error));
  }

  auto result = T{};
  if (auto status = args_internal::apply_values<T, 0>(result, collected.values); !status) {
    return std::unexpected(std::move(status.error()));
  }
  return result;
}

/**
 * @brief Parse a reflected Glaze object from argc/argv using explicit Glaze options.
 * @param argc Argument count received by main.
 * @param argv Argument vector received by main.
 * @return Parsed object on success, or an ArgsError describing help mode or the first parse failure.
 */
template <glz::opts Opts, typename T>
auto from_args(int argc, char const* const* argv) -> std::expected<T, ArgsError> {
  auto collected = args_internal::collect_values<T>(argc, argv);
  if (collected.help_requested) {
    return std::unexpected(args_internal::make_help_requested_error());
  }
  if (collected.error) {
    return std::unexpected(std::move(*collected.error));
  }

  auto result = T{};
  if (auto status = args_internal::apply_values<Opts, T, 0>(result, collected.values); !status) {
    return std::unexpected(std::move(status.error()));
  }
  return result;
}

}

#endif /* GLZ_UTIL_ARGS_HPP */
