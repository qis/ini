#pragma once
#include <algorithm>
#include <concepts>
#include <filesystem>
#include <limits>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <cstdint>

#ifndef INI_API
#if defined(_WIN32) || defined(__CYGWIN__)
#define INI_EXPORT __declspec(dllexport)
#define INI_IMPORT __declspec(dllimport)
#elif defined(__GNUC__) || defined(__clang__)
#define INI_EXPORT __attribute__((visibility("default")))
#define INI_IMPORT __attribute__((visibility("default")))
#else
#define INI_EXPORT
#define INI_IMPORT
#endif

#if defined(INI_STATIC)
#define INI_API
#elif defined(INI_EXPORTS)
#define INI_API INI_EXPORT
#elif defined(INI_SHARED)
#define INI_API INI_IMPORT
#else
#define INI_API
#endif
#endif

namespace ini {

/// Trims whitespace and newline on both ends.
constexpr std::string_view trim(std::string_view text) noexcept {
  constexpr std::string_view whitespace{ " \t\f\b\v\r\n", 7 };
  if (const auto pos = text.find_first_not_of(whitespace); pos != std::string_view::npos) {
    return text.substr(pos, text.find_last_not_of(whitespace) - pos + 1);
  }
  return {};
}

/// Trims whitespace and newline on both ends.
constexpr std::string_view trim(const char* text) noexcept {
  return text ? trim(std::string_view{ text }) : std::string_view{};
}

enum class errc : int {
  /// Unexpected exception escaped load/save path overloads.
  internal = 1,

  /// File has a non-UTF-8 BOM.
  invalid_encoding,
};

INI_API const std::error_category& category() noexcept;

inline std::error_code make_error_code(errc code) noexcept {
  return { static_cast<int>(code), category() };
}

template <class T, class... U>
concept none_of = !(std::same_as<T, U> || ...);

template <class T>
concept integer = std::integral<T> && none_of<T, bool, char, wchar_t, char8_t, char16_t, char32_t>;

template <class T>
concept pointer = std::is_pointer_v<T>;

// An immutable `name = value` pair.
class INI_API entry_view {
public:
  /// Constructs an invalid entry view.
  constexpr entry_view() noexcept = default;

  /// Reads value as bool.
  ///
  /// Converts value to lowercase, then:
  /// - returns `true` for `true|yes|on`
  /// - returns `false` for `false|no|off`
  ///
  /// Parses value using `get(double)` rules, then:
  /// - returns `true` if the result is not equal `0.0`
  /// - returns `false` if the result is equal to `0.0`
  ///
  /// Returns `fallback` if:
  /// - this entry view is not valid (`operator bool` returns false)
  /// - value is empty, +/-NaN, or neither a bool word nor a complete number
  ///
  [[nodiscard]] bool get(bool fallback) const noexcept;

  /// Reads value as float.
  ///
  /// Converts value to `float` using the following rules:
  /// - accepts one optional leading `+` or `-`
  /// - any additional leading sign is invalid
  /// - parses as `float`, clamps out-of-range to [lowest, max] of `float`
  /// - converts underflow to `0.0f`
  ///
  /// Returns `fallback` (as given) if:
  /// - this entry view is not valid (`operator bool` returns false)
  /// - value is empty, +/-NaN or not a complete number
  ///
  [[nodiscard]] float get(float fallback) const noexcept;

  /// Reads value as double.
  ///
  /// Converts value to `double` using the following rules:
  /// - accepts one optional leading `+` or `-`
  /// - any additional leading sign is invalid
  /// - parses as `double`, clamps out-of-range to [lowest, max] of `double`
  /// - converts underflow to `0.0`
  ///
  /// Returns `fallback` (as given) if:
  /// - this entry view is not valid (`operator bool` returns false)
  /// - value is empty, +/-NaN or not a complete number
  ///
  [[nodiscard]] double get(double fallback) const noexcept;

  /// Reads value as whole decimal number of type `T`.
  ///
  /// Converts value to `T` using the following rules:
  /// - accepts one optional leading `+` or `-`
  /// - any additional leading sign is invalid
  /// - parses an optionally signed 64-bit integer when value is integer text
  /// - otherwise parses as `double` using `get(double)` rules
  /// - rounds fractions to nearest, halves away from zero
  /// - clamps out-of-range to [min, max] of `T`
  ///
  /// Returns `fallback` if:
  /// - this entry view is not valid (`operator bool` returns false)
  /// - value is empty, +/-NaN or not a complete number
  ///
  template <integer T>
  [[nodiscard]] T get(T fallback) const noexcept {
    if (!state_) {
      return fallback;
    }
    if constexpr (std::is_signed_v<T>) {
      if (std::int64_t v; get_signed(v)) {
        constexpr auto min = std::numeric_limits<T>::min();
        constexpr auto max = std::numeric_limits<T>::max();
        return static_cast<T>(std::clamp<std::int64_t>(v, min, max));
      }
    } else if (std::uint64_t v; get_unsigned(v)) {
      return static_cast<T>(std::min<std::uint64_t>(v, std::numeric_limits<T>::max()));
    }
    return fallback;
  }

  /// Pointers would silently convert to `bool`.
  template <pointer T>
  void get(T) const = delete;

  /// Returns value.
  ///
  /// Returns an empty string view if:
  /// - this entry view is not valid (`operator bool` returns false)
  /// - value is an empty string or string view
  ///
  [[nodiscard]] std::string_view get() const noexcept;

  /// Returns the ASCII-lowercased name.
  ///
  /// Returns an empty string view if:
  /// - this entry view is not valid (`operator bool` returns false)
  ///
  [[nodiscard]] std::string_view name() const noexcept;

  /// Returns `true` if this entry view is valid.
  [[nodiscard]] constexpr explicit operator bool() const noexcept {
    return state_ != nullptr;
  }

protected:
  struct state;

  constexpr explicit entry_view(state* state) noexcept :
  state_{ state } {}

  state* state_{ nullptr };

private:
  friend class config;
  friend class section_view;

  bool get_signed(std::int64_t& value) const noexcept;
  bool get_unsigned(std::uint64_t& value) const noexcept;
};

// A mutable `name = value` pair.
class INI_API entry final : public entry_view {
public:
  /// Constructs an invalid entry.
  constexpr entry() noexcept = default;

  /// Writes a bool as `true` or `false`.
  ///
  /// Invalidates previously returned `get()` string view.
  ///
  /// Does nothing and returns `false` if:
  /// - this entry is not valid (`operator bool` returns false)
  ///
  bool set(bool value);

  /// Writes a float.
  ///
  /// Writes the shortest digits that `get(float)` reads back as the same value.
  /// - uses fixed notation for zero and magnitudes from 1e-4 up to (but excluding) 1e7
  /// - uses scientific notation (`1e-05`, `1.2345679e+08`) otherwise
  /// - the text always contains a `.` or an exponent
  /// - -/+Inf is replaced by lowest/max of float
  /// - -0.0 is replaced by 0.0
  /// - NaN clears value
  ///
  /// Invalidates previously returned `get()` string view.
  ///
  /// Does nothing and returns `false` if:
  /// - this entry is not valid (`operator bool` returns false)
  ///
  bool set(float value);

  /// Writes a double.
  ///
  /// Writes the shortest digits that `get(double)` reads back as the same value.
  /// - uses fixed notation for zero and magnitudes from 1e-4 up to (but excluding) 1e16
  /// - uses scientific notation (`1e-05`, `1.2345679e+16`) otherwise
  /// - the text always contains a `.` or an exponent
  /// - -/+Inf is replaced by lowest/max of double
  /// - -0.0 is replaced by 0.0
  /// - NaN clears value
  ///
  /// Invalidates previously returned `get()` string view.
  ///
  /// Does nothing and returns `false` if:
  /// - this entry is not valid (`operator bool` returns false)
  ///
  bool set(double value);

  /// Writes a whole decimal number of type `T`.
  ///
  /// Writes decimal digits, with a leading `-` for negative values.
  /// Exact for the whole range of `T`, including 64-bit values.
  /// Invalidates previously returned `get()` string view.
  ///
  /// Does nothing and returns `false` if:
  /// - this entry is not valid (`operator bool` returns false)
  ///
  template <integer T>
  bool set(T value) {
    if (!state_) {
      return false;
    }
    if constexpr (std::is_signed_v<T>) {
      set_signed(value);
    } else {
      set_unsigned(value);
    }
    return true;
  }

  /// Writes value.
  ///
  /// Transforms value by trimming it using `ini::trim`.
  /// Invalidates previously returned `get()` string view.
  ///
  /// Does nothing and returns `false` if:
  /// - this entry is not valid (`operator bool` returns false)
  /// - value contains any of `;#\r\n\0`
  /// - value contains invalid UTF-8
  ///
  bool set(std::string value);

  /// Writes value.
  ///
  /// Transforms value by trimming it using `ini::trim`.
  /// Invalidates previously returned `get()` string view.
  ///
  /// Does nothing and returns `false` if:
  /// - this entry is not valid (`operator bool` returns false)
  /// - value contains any of `;#\r\n\0`
  /// - value contains invalid UTF-8
  ///
  bool set(std::string_view value);

  /// Writes value.
  ///
  /// Transforms value by trimming it using `ini::trim`.
  /// Invalidates previously returned `get()` string view.
  ///
  /// Does nothing and returns `false` if:
  /// - this entry is not valid (`operator bool` returns false)
  /// - value contains any of `;#\r\n\0`
  /// - value contains invalid UTF-8
  ///
  bool set(const char* value);

  /// Pointers other than `const char*` would silently convert to `bool`.
  template <pointer T>
  void set(T) requires(!std::convertible_to<T, const char*>) = delete;

  /// Sets value to an empty string (`name =`).
  ///
  /// Invalidates previously returned `get()` string view.
  ///
  /// Does nothing and returns `false` if:
  /// - this entry is not valid (`operator bool` returns false)
  ///
  bool clear() noexcept;

private:
  friend class section;

  constexpr explicit entry(state* state) noexcept :
  entry_view(state) {}

  void set_signed(std::int64_t value);
  void set_unsigned(std::uint64_t value);
};

// An immutable `[name]` section.
class INI_API section_view {
public:
  /// Constructs an invalid section view.
  constexpr section_view() noexcept = default;

  /// Returns true if an entry with name `name` exists.
  ///
  /// Returns `false` if:
  /// - this section view is not valid (`operator bool` returns false)
  /// - no entry with name `name` exists
  ///
  [[nodiscard]] bool contains(std::string_view name) const;

  /// Returns view to existing entry.
  ///
  /// Returns view to an invalid entry if:
  /// - this section view is not valid (`operator bool` returns false)
  /// - no entry with name `name` exists
  ///
  [[nodiscard]] entry_view find(std::string_view name) const;

  /// Returns view to existing entry.
  ///
  /// Returns view to an invalid entry if:
  /// - this section view is not valid (`operator bool` returns false)
  /// - no entry with name `name` exists
  ///
  entry_view operator[](std::string_view name) const {
    return find(name);
  }

  /// Returns the ASCII-lowercased section name without brackets.
  ///
  /// Returns an empty string view if:
  /// - this section view is not valid (`operator bool` returns false)
  ///
  [[nodiscard]] std::string_view name() const noexcept;

  /// Returns `true` if this section is valid.
  [[nodiscard]] constexpr explicit operator bool() const noexcept {
    return state_ != nullptr;
  }

protected:
  struct state;

  constexpr explicit section_view(state* state) noexcept :
  state_{ state } {}

  state* state_{ nullptr };

private:
  friend class config;
};

// A mutable `[name]` section.
class INI_API section final : public section_view {
public:
  using section_view::find;
  using section_view::operator[];

  /// Constructs an invalid section.
  constexpr section() noexcept = default;

  /// Returns existing entry or appends a missing entry at section end.
  ///
  /// Appending invalidates previously returned entries.
  ///
  /// Returns an invalid entry if:
  /// - this section is not valid (`operator bool` returns false)
  /// - name starts with `[` or a whitespace
  /// - name contains any of `=;#\r\n\0`
  /// - name contains invalid UTF-8
  /// - name ends with a whitespace
  /// - name is empty
  ///
  entry operator[](std::string_view name) {
    if (auto e = find(name)) {
      return e;
    }
    return add(name);
  }

  /// Returns existing entry.
  ///
  /// Returns an invalid entry if:
  /// - this section is not valid (`operator bool` returns false)
  /// - no entry with name `name` exists
  ///
  [[nodiscard]] entry find(std::string_view name);

  /// Removes entry, including associated leading and in-line comments.
  ///
  /// Invalidates previously returned entries.
  ///
  /// Does nothing and returns `false` if:
  /// - this section is not valid (`operator bool` returns false)
  ///
  bool remove(std::string_view name);

  /// Removes all entries.
  ///
  /// Invalidates previously returned entries.
  ///
  /// Does nothing and returns `false` if:
  /// - this section is not valid (`operator bool` returns false)
  ///
  bool clear();

private:
  friend class config;

  constexpr explicit section(state* state) noexcept :
  section_view{ state } {}

  entry add(std::string_view name);
};

// An ini file.
class INI_API config final {
public:
  /// Format options used by `save`.
  struct format {
    bool bom{ false };       ///< adds UTF-8 BOM
    bool crlf{ false };      ///< uses CRLF line endings
    bool comments{ false };  ///< includes comments added by `load`
  };

  config();

  config(config&& other) noexcept;
  config& operator=(config&& other) noexcept;

  ~config();

  /// Returns view to existing section.
  ///
  /// Returns view to an invalid section if:
  /// - this section view is not valid (`operator bool` returns false)
  /// - no section with name `name` exists
  ///
  section_view operator[](std::string_view name) const {
    return find(name);
  }

  /// Returns existing section or appends a missing section at config end.
  ///
  /// Appending invalidates previously returned sections and their entries.
  /// An empty name returns the root section.
  ///
  /// Returns an invalid section if:
  /// - this config is not valid (`operator bool` returns false)
  /// - name starts with a whitespace
  /// - name contains any of `[];#\r\n\0`
  /// - name contains invalid UTF-8
  /// - name ends with a whitespace
  ///
  section operator[](std::string_view name) {
    if (auto e = find(name)) {
      return e;
    }
    return add(name);
  }

  /// Returns true if a section with `name` exists.
  [[nodiscard]] bool contains(std::string_view name) const;

  /// Returns view to existing section, or empty view if missing.
  [[nodiscard]] section_view find(std::string_view name) const;

  /// Returns existing section, or invalid section if missing.
  [[nodiscard]] section find(std::string_view name);

  /// Removes section, including associated leading and in-line comments.
  ///
  /// Invalidates previously returned sections and their entries.
  ///
  /// Does nothing and returns `false` if:
  /// - this config is not valid (`operator bool` returns false)
  ///
  bool remove(std::string_view name);

  /// Resets config to a valid, empty state.
  ///
  /// Invalidates previously returned sections and their entries.
  ///
  void clear();

  /// Reads `is` as a UTF-8 INI file, replacing this config on success.
  /// Skips UTF-8 BOM. UTF-16/32 BOM returns `ini::errc::invalid_encoding`.
  /// Input larger than a non-negative `limit` returns `std::errc::value_too_large`.
  /// All previous sections, entries and views are invalidated.
  /// Names have their ASCII letters folded to lowercase.
  /// A failed load leaves the config unchanged.
  ///
  /// Invalid UTF-8 or NUL in an in-line comment causes the parser to drop that comment.
  /// Invalid UTF-8 or NUL in a standalone comment causes the parser to drop the entire
  /// pending comment block.
  ///
  /// A trimmed line beginning with `[` is always parsed as a section header.
  /// Invalid section headers (missing `]`, extra brackets, empty name, non-comment
  /// text after `]` or invalid UTF-8 or NUL in the name) cause the parser to disregard
  /// the whole section, including the preceding comment block.
  ///
  /// Invalid entries (missing `=`, empty name, a comment marker before `=`
  /// or invalid UTF-8 or NUL in the name or value) cause the parser to disregard
  /// the entry, including the preceding comment block.
  ///
  /// Exceptions: Failed allocations and `is` operations may throw.
  ///
  std::error_code load(std::istream& is, std::streamsize limit = -1);

  /// Loads `filename` using the `load(std::istream& is)` overload.
  /// Files larger than 64 MiB return `std::errc::value_too_large`.
  std::error_code load(const std::filesystem::path& filename) noexcept;

  /// Saves this config as UTF-8 using `options.bom` and `options.crlf`.
  ///
  /// Root entries are written first without a header.
  /// Values are written as stored and are not validated.
  /// Descriptions use `#`, inline comments use `;`, and inline comments align
  /// within each block separated by descriptions or empty lines, with at least
  /// two spaces before `;`.
  ///
  /// With comments enabled, a description is preceded by an empty line unless it
  /// is first in the file, and an entry with a description is followed by an
  /// empty line unless it is last.
  ///
  /// An invalid config returns `std::errc::invalid_argument`.
  ///
  /// Exceptions: Failed allocations and `os` operations may throw.
  ///
  std::error_code save(std::ostream& os, const format& options = default_format()) const;

  /// Saves this config to `filename` using the `save(std::ostream& os, ...)` overload.
  /// Symlinks are followed. An application crash may leave behind a corrupted file.
  /// Serialized output larger than 64 MiB returns `std::errc::value_too_large`.
  std::error_code save(const std::filesystem::path& filename,
    const format& options = default_system_format()) const noexcept;

  /// Returns `true` if this config is valid.
  [[nodiscard]] constexpr explicit operator bool() const noexcept {
    return state_ != nullptr;
  }

private:
  struct state;

  static constexpr format default_format() noexcept {
    return {};
  }

  static constexpr format default_system_format() noexcept {
    format format = default_format();
#ifdef _WIN32
    format.bom = true;
    format.crlf = true;
#endif
    format.comments = true;
    return format;
  }

  section add(std::string_view name);

  std::unique_ptr<state> state_{ nullptr };
};

/// Writes entry name and value.
inline std::ostream& operator<<(std::ostream& os, const entry_view& e) {
  return os << e.name() << " = " << e.get();
}

/// Writes config using LF line endings, without UTF-8 BOM and without comments.
inline std::ostream& operator<<(std::ostream& os, const config& config) {
  [[maybe_unused]] const auto ec = config.save(os, { .comments = false });
  return os;
}

}  // namespace ini

#ifndef INI_MODULE
template <>
struct std::is_error_code_enum<ini::errc> : std::true_type {};
#endif
