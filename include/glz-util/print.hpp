#ifndef GLZ_UTIL_PRINT_HPP
#define GLZ_UTIL_PRINT_HPP

#include <cstddef>
#include <ostream>

#include "glaze/glaze.hpp"

namespace glz_util {

namespace print_internal {

template <typename T, std::size_t IDX>
auto print_members_impl(T const& value, std::ostream& os) -> void {
  if constexpr (IDX < glz::reflect<T>::size) {
    auto const  field_name  = glz::reflect<T>::keys[IDX];
    auto const& field_value = [&]() -> decltype(auto) {
      if constexpr (glz::reflectable<T>) {
        // メタ情報がない場合はstd::tupleにしてから取得する
        return glz::get<IDX>(glz::to_tie(value));
      } else {
        // メタ情報がある場合はメタ情報を利用して取得する
        auto& member = glz::get<IDX>(glz::reflect<T>::values);
        return glz::get_member(value, member);
      }
    }();
    os << IDX << " " << field_name << " " << field_value << '\n';

    print_members_impl<T, IDX + 1>(value, os);
  }
}

}

/**
 * @brief 構造体の全フィールドを "インデックス キー名 値" の形式でストリームに出力する。
 * @tparam T Glaze で反射可能な型。
 * @param value 出力対象のオブジェクト。
 * @param os 出力先ストリーム。
 */
template <typename T>
  requires (glz::reflectable<T> || glz::glaze_object_t<T>)
auto print_members(T const& value, std::ostream& os) -> void {
  print_internal::print_members_impl<T, 0>(value, os);
}

}  // namespace glz_util

#endif /* GLZ_UTIL_PRINT_HPP */
