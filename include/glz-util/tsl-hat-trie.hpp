#ifndef GLZ_UTIL_TSL_HAT_TRIE_HPP
#define GLZ_UTIL_TSL_HAT_TRIE_HPP

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "glaze/glaze.hpp"

#if __has_include("tsl/htrie_map.h")
#include "tsl/htrie_map.h"
#endif

#if __has_include("tsl/htrie_set.h")
#include "tsl/htrie_set.h"
#endif

namespace glz_util {

#if __has_include("tsl/htrie_map.h")
template<class CharT,
         class T,
         class Hash = tsl::ah::str_hash<CharT>,
         class KeySizeT = std::uint16_t>
class htrie_map_wrapper {
public:
  using key_type = std::basic_string_view<CharT>;
  using base_type = tsl::htrie_map<CharT, T, Hash, KeySizeT>;

  htrie_map_wrapper() = default;
  explicit htrie_map_wrapper(base_type map) : map_(std::move(map)) {}

  /// Glaze の range 検出および反復に使用するイテレータ（ベースクラスに委譲）
  auto begin()       { return map_.begin(); }
  auto end()         { return map_.end(); }
  auto begin() const { return map_.begin(); }
  auto end()   const { return map_.end(); }

  [[nodiscard]]
  base_type& raw() { return map_; }
  [[nodiscard]]
  const base_type& raw() const { return map_; }

private:
  base_type map_{};
};
#endif

#if __has_include("tsl/htrie_set.h")

template<class CharT,
         class Hash = tsl::ah::str_hash<CharT>,
         class KeySizeT = std::uint16_t>
class htrie_set_wrapper {
public:
  using value_type = std::basic_string_view<CharT>;
  using key_type = value_type;
  using base_type = tsl::htrie_set<CharT, Hash, KeySizeT>;

  htrie_set_wrapper() = default;
  explicit htrie_set_wrapper(base_type set) : set_(std::move(set)) {}

  [[nodiscard]]
  base_type& raw() { return set_; }
  [[nodiscard]]
  const base_type& raw() const { return set_; }

private:
  base_type set_{};
};

#endif

}  // namespace glz_util

namespace glz {

#if __has_include("tsl/htrie_map.h")

/// htrie_map_wrapper を JSON オブジェクトとして読み書きするためのカスタムシリアライザ
template<class CharT, class T, class Hash, class KeySizeT>
struct meta<glz_util::htrie_map_wrapper<CharT, T, Hash, KeySizeT>> {
  static constexpr auto custom_read  = true;
  static constexpr auto custom_write = true;
};

/**
 * @brief JSON オブジェクトから htrie_map_wrapper へ読み込む。
 *        一旦 std::map に読み込み、各エントリをトライに挿入する。
 */
template<class CharT, class T, class Hash, class KeySizeT>
struct from<JSON, glz_util::htrie_map_wrapper<CharT, T, Hash, KeySizeT>> {
  template <auto Opts>
  static auto op(glz_util::htrie_map_wrapper<CharT, T, Hash, KeySizeT>& value,
                 is_context auto&&                                   ctx,
                 auto&&                                              it,
                 auto                                                end) -> void {
    auto entries = std::map<std::basic_string<CharT>, T>{};
    parse<JSON>::op<Opts>(entries, ctx, it, end);
    if (ctx.error != error_code::none) {
      return;
    }

    value.raw().clear();
    for (auto& [key, val] : entries) {
      value.raw().insert_ks(key.data(), key.size(), std::move(val));
    }
  }
};

/**
 * @brief htrie_map_wrapper を JSON オブジェクトとして書き出す。
 *        中間コンテナを介さず直接シリアライズする。
 */
template<class CharT, class T, class Hash, class KeySizeT>
struct to<JSON, glz_util::htrie_map_wrapper<CharT, T, Hash, KeySizeT>> {
  template <auto Opts>
  static auto op(glz_util::htrie_map_wrapper<CharT, T, Hash, KeySizeT> const& value,
                 is_context auto&&                                           ctx,
                 auto&&                                                      b,
                 auto&                                                       ix) -> void {
    if constexpr (!check_opening_handled(Opts)) {
      if (!ensure_space(ctx, b, ix + write_padding_bytes)) [[unlikely]] {
        return;
      }
      dump('{', b, ix);
    }

    auto const& raw = value.raw();
    auto key_buffer = std::basic_string<CharT>{};
    bool first = true;
    bool indented = false;

    auto restore_indent = [&] {
      if constexpr (!check_opening_handled(Opts) && Opts.prettify) {
        if (indented) {
          ctx.depth -= check_indentation_width(Opts);
          indented = false;
        }
      }
    };

    if (!raw.empty()) {
      for (auto iter = raw.cbegin(); iter != raw.cend(); ++iter) {
        if constexpr (null_t<T> && Opts.skip_null_members) {
          if (skip_member<Opts>(*iter)) {
            continue;
          }
        }

        if (first) {
          if constexpr (!check_opening_handled(Opts) && Opts.prettify) {
            ctx.depth += check_indentation_width(Opts);
            indented = true;
            if (!ensure_space(ctx, b, ix + ctx.depth + write_padding_bytes)) [[unlikely]] {
              restore_indent();
              return;
            }
            dump('\n', b, ix);
            fill_bytes(&b[ix], check_indentation_char(Opts), ctx.depth);
            ix += ctx.depth;
          }
        } else {
          write_object_entry_separator<Opts>(ctx, b, ix);
          if (bool(ctx.error)) [[unlikely]] {
            restore_indent();
            return;
          }
        }

        iter.key(key_buffer);
        write_pair_content<Opts>(std::basic_string_view<CharT>{key_buffer}, *iter, ctx, b, ix);
        if (bool(ctx.error)) [[unlikely]] {
          restore_indent();
          return;
        }
        first = false;
      }
    }

    if (!first) {
      if constexpr (!check_opening_handled(Opts) && Opts.prettify) {
        ctx.depth -= check_indentation_width(Opts);
        indented = false;
        if (!ensure_space(ctx, b, ix + ctx.depth + write_padding_bytes)) [[unlikely]] {
          return;
        }
        dump('\n', b, ix);
        fill_bytes(&b[ix], check_indentation_char(Opts), ctx.depth);
        ix += ctx.depth;
      }
    } else {
      restore_indent();
    }

    if constexpr (!check_closing_handled(Opts)) {
      if (!ensure_space(ctx, b, ix + write_padding_bytes)) [[unlikely]] {
        return;
      }
      dump('}', b, ix);
    }
  }
};

#endif

#if __has_include("tsl/htrie_set.h")

/// htrie_set_wrapper を JSON 配列として読み書きするためのカスタムシリアライザ
template<class CharT, class Hash, class KeySizeT>
struct meta<glz_util::htrie_set_wrapper<CharT, Hash, KeySizeT>> {
  static constexpr auto custom_read  = true;
  static constexpr auto custom_write = true;
};

/**
 * @brief JSON 配列から htrie_set_wrapper へ読み込む。
 *        各要素は文字列として解釈され、トライに挿入される。
 */
template<class CharT, class Hash, class KeySizeT>
struct from<JSON, glz_util::htrie_set_wrapper<CharT, Hash, KeySizeT>> {
  template <auto Opts>
  static auto op(glz_util::htrie_set_wrapper<CharT, Hash, KeySizeT>& value,
                 is_context auto&&                                  ctx,
                 auto&&                                             it,
                 auto                                               end) -> void {
    auto strs = std::vector<std::basic_string<CharT>>{};
    parse<JSON>::op<Opts>(strs, ctx, it, end);
    if (ctx.error != error_code::none) {
      return;
    }

    value.raw().clear();
    for (auto const& s : strs) {
      value.raw().insert(s);
    }
  }
};

/**
 * @brief htrie_set_wrapper を JSON 配列として書き出す。
 *        各キーは文字列として書き出される。
 */
template<class CharT, class Hash, class KeySizeT>
struct to<JSON, glz_util::htrie_set_wrapper<CharT, Hash, KeySizeT>> {
  template <auto Opts>
  static auto op(glz_util::htrie_set_wrapper<CharT, Hash, KeySizeT> const& value,
                 is_context auto&&                                        ctx,
                 auto&&                                                   b,
                 auto&                                                    ix) -> void {
    auto keys = std::vector<std::basic_string<CharT>>{};
    keys.reserve(value.raw().size());

    for (auto iter = value.raw().cbegin(); iter != value.raw().cend(); ++iter) {
      keys.emplace_back(iter.key());
    }

    serialize<JSON>::op<Opts>(keys, ctx, b, ix);
  }
};

#endif

}  // namespace glz

#endif /* GLZ_UTIL_TSL_HAT_TRIE_HPP */
