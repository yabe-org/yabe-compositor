#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

namespace yabe::core::setting::schema {
template <typename T>
struct EnumEntry {
  std::string_view name;
  T                value;
};

/// @brief specialize it to accept a string as T in the setting
/// @details the specialization must define `static constexpr std::array
///          kEntries` that has `EnumEntry<T>` for each enumerator of T.
///          enumerators of T must be consecutive from 0 and the last one must
///          be `COUNT` (it is not a valid value)
template <typename T>
struct EnumTraits;

template <typename T>
concept SettingEnum = std::is_enum_v<T> && requires {
  EnumTraits<T>::kEntries;
  T::COUNT;
};

namespace detail {
template <SettingEnum T>
consteval bool has_one_entry_for_each_enumerator() {
  constexpr auto& kEntries = EnumTraits<T>::kEntries;
  constexpr auto  kCount   = static_cast<std::size_t>(T::COUNT);
  if (kEntries.size() != kCount) {
    return false;
  }
  std::array<bool, kCount> found{};
  for (const auto& entry : kEntries) {
    const auto index = static_cast<std::size_t>(entry.value);
    if (index >= kCount || found.at(index)) {
      return false;
    }
    found.at(index) = true;
  }
  return true;
}

template <SettingEnum T>
consteval bool has_unique_nonempty_names() {
  constexpr auto& kEntries = EnumTraits<T>::kEntries;
  for (std::size_t i = 0; i < kEntries.size(); ++i) {
    if (kEntries.at(i).name.empty()) {
      return false;
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (kEntries.at(i).name == kEntries.at(j).name) {
        return false;
      }
    }
  }
  return true;
}
}  // namespace detail

template <SettingEnum T>
consteval void check_enum_entries() {
  static_assert(detail::has_one_entry_for_each_enumerator<T>(),
      "EnumTraits<T>::kEntries must have exactly one entry for each "
      "enumerator before COUNT");
  static_assert(detail::has_unique_nonempty_names<T>(),
      "names in EnumTraits<T>::kEntries must be non-empty and unique");
}

/// @brief returns std::nullopt if `name` is not one of the entries
template <SettingEnum T>
constexpr std::optional<T> parse_enum(std::string_view name) {
  check_enum_entries<T>();
  for (const auto& entry : EnumTraits<T>::kEntries) {
    if (entry.name == name) {
      return entry.value;
    }
  }
  return std::nullopt;
}

/// @brief returns an empty string if `value` is not one of the entries
template <SettingEnum T>
constexpr std::string_view enum_name(T value) {
  check_enum_entries<T>();
  for (const auto& entry : EnumTraits<T>::kEntries) {
    if (entry.value == value) {
      return entry.name;
    }
  }
  return {};
}

/// @brief returns names of the entries like `"x" | "y" | "z"`
template <SettingEnum T>
std::string joined_enum_names() {
  check_enum_entries<T>();
  std::string result;
  for (const auto& entry : EnumTraits<T>::kEntries) {
    if (!result.empty()) {
      result += " | ";
    }
    result += '"';
    result += entry.name;
    result += '"';
  }
  return result;
}
}  // namespace yabe::core::setting::schema
