#ifndef GLZ_UTIL_DIFF_HPP
#define GLZ_UTIL_DIFF_HPP

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "glaze/glaze.hpp"

namespace glz_util {

/**
 * @brief Represents one changed reflected field between two objects.
 */
struct FieldDiff {
  std::string key;    ///< glz::meta で定義されたキー名
  std::string before; ///< glz::write_json で文字列化した旧値
  std::string after;  ///< glz::write_json で文字列化した新値
};

namespace diff_internal {

template <typename T>
concept reflected_object = glz::reflectable<T> || glz::glaze_object_t<T>;

template <typename Field>
concept json_writable = requires(Field const& field) {
  glz::write_json(field);
};

template <std::size_t IDX, typename T>
auto get_field(T&& value) -> decltype(auto) {
  using U = std::remove_cvref_t<T>;

  if constexpr (glz::reflectable<U>) {
    return glz::get<IDX>(glz::to_tie(std::forward<T>(value)));
  } else {
    auto& member = glz::get<IDX>(glz::reflect<U>::values);
    return glz::get_member(std::forward<T>(value), member);
  }
}

template <typename T, std::size_t IDX>
using field_type_t = std::remove_cvref_t<decltype(get_field<IDX>(std::declval<T const&>()))>;

template <typename T>
struct is_optional : std::false_type {};

template <typename T>
struct is_optional<std::optional<T>> : std::true_type {};

template <typename T>
inline constexpr bool is_optional_v = is_optional<std::remove_cvref_t<T>>::value;

template <typename T>
struct is_variant : std::false_type {};

template <typename... Types>
struct is_variant<std::variant<Types...>> : std::true_type {};

template <typename T>
inline constexpr bool is_variant_v = is_variant<std::remove_cvref_t<T>>::value;

template <typename T>
concept tuple_like = requires { std::tuple_size<T>::value; };

template <typename T>
concept string_like = std::same_as<T, std::string> || std::same_as<T, std::string_view>;

template <typename T>
concept unordered_associative = requires(T const& container) {
  typename T::key_type;
  typename T::hasher;
  typename T::key_equal;
  { container.hash_function() };
  { container.key_eq() };
  { container.bucket_count() } -> std::convertible_to<std::size_t>;
};

template <typename T, typename... Visited>
struct contains_floating_point_impl;

template <typename T, typename... Visited>
inline constexpr bool contains_floating_point_v =
  contains_floating_point_impl<std::remove_cvref_t<T>, Visited...>::value;

template <typename T, std::size_t IDX = 0, typename... Visited>
consteval auto reflected_contains_floating_point() -> bool {
  if constexpr (IDX < glz::reflect<T>::size) {
    using field_type = field_type_t<T, IDX>;
    return contains_floating_point_v<field_type, Visited...> ||
           reflected_contains_floating_point<T, IDX + 1, Visited...>();
  } else {
    return false;
  }
}

template <typename T, typename... Visited>
struct contains_floating_point_impl {
  static constexpr bool value = [] {
    if constexpr (std::is_floating_point_v<T>) {
      return true;
    } else if constexpr ((std::same_as<T, Visited> || ...)) {
      return false;
    } else if constexpr (glz::reflectable<T> || glz::glaze_object_t<T>) {
      return reflected_contains_floating_point<T, 0, T, Visited...>();
    } else if constexpr (std::ranges::input_range<T> && !string_like<T>) {
      return contains_floating_point_v<std::ranges::range_value_t<T>, T, Visited...>;
    } else if constexpr (tuple_like<T>) {
      return []<std::size_t... IDX>(std::index_sequence<IDX...>) {
        return (contains_floating_point_v<std::tuple_element_t<IDX, T>, T, Visited...> || ...);
      }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
      return false;
    }
  }();
};

template <typename T, typename... Visited>
struct contains_floating_point_impl<std::optional<T>, Visited...> {
  static constexpr bool value = contains_floating_point_v<T, Visited...>;
};

template <typename First, typename Second, typename... Visited>
struct contains_floating_point_impl<std::pair<First, Second>, Visited...> {
  static constexpr bool value =
    contains_floating_point_v<First, Visited...> || contains_floating_point_v<Second, Visited...>;
};

template <typename... Types, typename... Visited>
struct contains_floating_point_impl<std::variant<Types...>, Visited...> {
  static constexpr bool value = (contains_floating_point_v<Types, Visited...> || ...);
};

template <typename T, std::size_t IDX = 0>
consteval auto all_fields_json_writable() -> bool {
  if constexpr (IDX < glz::reflect<T>::size) {
    return json_writable<field_type_t<T, IDX>> && all_fields_json_writable<T, IDX + 1>();
  } else {
    return true;
  }
}

template <typename Field>
auto write_field_json(std::string_view key, Field const& field) -> std::string {
  auto json = glz::write_json(field);
  // all_fields_json_writable<T>() の consteval 制約により、このパスは到達不能。
  // 防御的セーフティネットとして保持。
  if (!json) {
    throw std::runtime_error("glz_util::diff_members failed to serialize field: " + std::string{key});
  }
  return std::move(*json);
}

template <typename T>
auto json_equal(T const& before, T const& after) -> bool;

template <typename T, std::size_t IDX = 0>
auto reflected_json_equal(T const& before, T const& after) -> bool {
  if constexpr (IDX < glz::reflect<T>::size) {
    auto const& before_field = get_field<IDX>(before);
    auto const& after_field = get_field<IDX>(after);
    return json_equal(before_field, after_field) && reflected_json_equal<T, IDX + 1>(before, after);
  } else {
    return true;
  }
}

template <typename T>
concept unique_unordered_associative = unordered_associative<T> &&
  requires(T& container, typename T::value_type const& value) {
    { container.insert(value) } -> std::same_as<std::pair<typename T::iterator, bool>>;
  };

template <typename T>
auto unordered_json_equal(T const& before, T const& after) -> bool {
  if (before.size() != after.size()) {
    return false;
  }
  if constexpr (requires { typename T::mapped_type; }) {
    if constexpr (unique_unordered_associative<T>) {
      for (auto const& entry : before) {
        auto const found = after.find(entry.first);
        if (found == after.end()) {
          return false;
        }
        if (!json_equal(entry.first, found->first) || !json_equal(entry.second, found->second)) {
          return false;
        }
      }
      return true;
    } else {
      auto matched = std::vector<bool>(after.size(), false);
      for (auto const& entry : before) {
        bool found = false;
        auto index = std::size_t{0};
        for (auto it = after.begin(); it != after.end(); ++it, ++index) {
          if (!matched[index] && json_equal(entry.first, it->first) &&
              json_equal(entry.second, it->second)) {
            matched[index] = true;
            found = true;
            break;
          }
        }
        if (!found) {
          return false;
        }
      }
      return true;
    }
  } else {
    if constexpr (unique_unordered_associative<T>) {
      for (auto const& element : before) {
        auto const found = after.find(element);
        if (found == after.end() || !json_equal(element, *found)) {
          return false;
        }
      }
      return true;
    } else {
      auto matched = std::vector<bool>(after.size(), false);
      for (auto const& element : before) {
        bool found = false;
        auto index = std::size_t{0};
        for (auto it = after.begin(); it != after.end(); ++it, ++index) {
          if (!matched[index] && json_equal(element, *it)) {
            matched[index] = true;
            found = true;
            break;
          }
        }
        if (!found) {
          return false;
        }
      }
      return true;
    }
  }
}

template <typename T>
auto json_equal(T const& before, T const& after) -> bool {
  using U = std::remove_cvref_t<T>;

  if constexpr (std::is_floating_point_v<U>) {
    if (std::isnan(before) && std::isnan(after)) {
      return true;
    }
    if (std::isnan(before) || std::isnan(after)) {
      return false;
    }
    if (before == after) {
      if (before == U{0} && after == U{0}) {
        return std::signbit(before) == std::signbit(after);
      }
      return true;
    }
    return false;
  } else if constexpr (unordered_associative<U>) {
    return unordered_json_equal(before, after);
  } else if constexpr (std::ranges::input_range<U> && !string_like<U>) {
    return std::ranges::equal(before, after, [](auto const& lhs, auto const& rhs) {
      return json_equal(lhs, rhs);
    });
  } else if constexpr (is_optional_v<U>) {
    if (before.has_value() != after.has_value()) {
      return false;
    }
    return !before.has_value() || json_equal(*before, *after);
  } else if constexpr (is_variant_v<U>) {
    if (before.index() != after.index()) {
      return false;
    }
    if (before.valueless_by_exception()) {
      return true;
    }
    return [&]<std::size_t... IDX>(std::index_sequence<IDX...>) {
      bool equal = false;
      ((before.index() == IDX
          ? (equal = json_equal(std::get<IDX>(before), std::get<IDX>(after)), true)
          : false) ||
       ...);
      return equal;
    }(std::make_index_sequence<std::variant_size_v<U>>{});
  } else if constexpr (tuple_like<U>) {
    return [&]<std::size_t... IDX>(std::index_sequence<IDX...>) {
      return (json_equal(std::get<IDX>(before), std::get<IDX>(after)) && ...);
    }(std::make_index_sequence<std::tuple_size_v<U>>{});
  } else if constexpr (glz::reflectable<U> || glz::glaze_object_t<U>) {
    return reflected_json_equal<U, 0>(before, after);
  } else if constexpr (std::equality_comparable<U>) {
    return before == after;
  } else {
    return write_field_json("", before) == write_field_json("", after);
  }
}

template <typename T, std::size_t IDX>
auto collect_diffs(T const& before, T const& after, std::vector<FieldDiff>& diffs) -> void {
  if constexpr (IDX < glz::reflect<T>::size) {
    auto const& before_field = get_field<IDX>(before);
    auto const& after_field = get_field<IDX>(after);

    bool changed = true;
    using field_type = field_type_t<T, IDX>;
    if constexpr (!contains_floating_point_v<field_type> && std::equality_comparable<field_type>) {
      changed = !(before_field == after_field);
    } else if constexpr (contains_floating_point_v<field_type>) {
      changed = !json_equal(before_field, after_field);
    }

    if (changed) {
      auto const key = glz::reflect<T>::keys[IDX];
      auto const key_sv = std::string_view{key.data(), key.size()};
      auto before_json = write_field_json(key_sv, before_field);
      auto after_json = write_field_json(key_sv, after_field);
      if (before_json != after_json) {
        diffs.push_back(FieldDiff{
          .key = std::string{key_sv},
          .before = std::move(before_json),
          .after = std::move(after_json),
        });
      }
    }

    collect_diffs<T, IDX + 1>(before, after, diffs);
  }
}

}

/**
 * @brief Compare two reflected objects of the same type and return changed fields.
 * @tparam T A Glaze-reflectable type whose fields are writable with glz::write_json.
 * @param before Source object before the change.
 * @param after Source object after the change.
 * @return A list of changed fields in reflected order. Returns an empty vector when there is no difference.
 */
template <typename T>
  requires (diff_internal::reflected_object<T> && diff_internal::all_fields_json_writable<T>())
[[nodiscard]] auto diff_members(T const& before, T const& after) -> std::vector<FieldDiff> {
  auto diffs = std::vector<FieldDiff>{};
  diff_internal::collect_diffs<T, 0>(before, after, diffs);
  return diffs;
}

}  // namespace glz_util

template <>
struct glz::meta<glz_util::FieldDiff> {
  using T = glz_util::FieldDiff;

  static constexpr auto value = glz::object(
    "key", &T::key,
    "before", &T::before,
    "after", &T::after
  );
};

#endif /* GLZ_UTIL_DIFF_HPP */
