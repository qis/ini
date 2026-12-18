#if !defined(INI_EXPORTS) && !defined(INI_STATIC)
#define INI_STATIC
#endif
#include "ini.hpp"
#include <utf8proc.h>
#include <array>
#include <bit>
#include <charconv>
#include <functional>
#include <memory>
#include <new>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>
#include <cassert>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace ini {
namespace detail {

struct category final : std::error_category {
  [[nodiscard]] const char* name() const noexcept override {
    return "ini";
  }

  [[nodiscard]] std::string message(int code) const override {
    switch (static_cast<errc>(code)) {
    case errc::internal:
      return "Unexpected exception";
    case errc::invalid_encoding:
      return "Invalid encoding";
    }
    return "Unknown error";
  }
};

}  // namespace detail

const std::error_category& category() noexcept {
  static const detail::category value;
  return value;
}

static constexpr std::size_t alignment{ 80 };
static constexpr std::size_t find_size{ 32 };
static constexpr std::size_t file_size{ 64uz * 1'024 * 1'024 };
static constexpr std::string_view true_text{ "true" };
static constexpr std::string_view false_text{ "false" };

static constexpr char lower_ascii(char c) {
  if (c >= 'A' && c <= 'Z') {
    return static_cast<char>(c + ('a' - 'A'));
  }
  return c;
}

template <class Index>
static Index::iterator find_name(Index& index, std::string_view name) {
  if (name.empty()) {
    return index.find(name);
  }
  if (name.size() <= find_size) {
    std::array<char, find_size> lower;
    std::transform(name.data(), name.data() + name.size(), lower.data(), lower_ascii);
    name = std::string_view{ lower.data(), name.size() };
    return index.find(name);
  }
  std::vector<char> lower{ name.data(), name.data() + name.size() };
  std::transform(lower.data(), lower.data() + lower.size(), lower.data(), lower_ascii);
  name = std::string_view{ lower.data(), lower.size() };
  return index.find(name);
}

static std::size_t display_width(std::string_view text) {
  std::size_t width{};
  auto p = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  const auto end = p + text.size();
  auto last_width = 0;
  auto joined = false;
  while (p < end) {
    utf8proc_int32_t cp{};
    const auto length = utf8proc_iterate(p, end - p, &cp);
    if (length < 0) {
      break;
    }
    p += length;
    if (cp == 0x200D) {
      joined = true;
      continue;
    }
    if (cp == 0xFE0F) {
      if (last_width == 1) {
        ++width;
      }
      continue;
    }
    if (cp == 0xFE0E || (cp >= 0x1F3FB && cp <= 0x1F3FF)) {
      continue;
    }
    if (joined) {
      joined = false;
      continue;
    }
    const auto codepoint = utf8proc_charwidth(cp);
    width += static_cast<std::size_t>(codepoint);
    last_width = codepoint;
  }
  return width;
}

static inline bool valid_utf8(std::string_view text) {
  auto it = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  const auto end = it + text.size();
  while (it < end) {
    utf8proc_int32_t cp{};
    const auto length = utf8proc_iterate(it, end - it, &cp);
    if (length < 0 || cp == 0) {
      return false;
    }
    it += length;
  }
  return true;
}

static consteval std::uint64_t pack(const char* s, std::size_t size) {
  static_assert(std::endian::native == std::endian::little);
  std::uint64_t v = 0;
  for (std::size_t i = 0; i < size; ++i) {
    v |= static_cast<std::uint64_t>(static_cast<unsigned char>(s[i]) | 0x20u) << (i * 8u);
  }
  return v;
}

// Removes one leading '+', but only when no other sign follows. A leading '-'
// is left for `from_chars`; any additional leading sign remains and fails to parse.
static constexpr std::string_view strip_plus(std::string_view s) noexcept {
  if (s.size() > 1 && s[0] == '+' && s[1] != '+' && s[1] != '-') {
    s.remove_prefix(1);
  }
  return s;
}

// `s` is a well-formed decimal real that `std::from_chars` rejected with `result_out_of_range`.
// `from_chars` does not say whether it was too big or too small, so look at the magnitude:
// decimal exponent of the first significant digit plus the explicit exponent.
static bool is_overflow(std::string_view s) noexcept {
  if (!s.empty() && (s[0] == '-' || s[0] == '+')) {
    s.remove_prefix(1);
  }
  const auto e = s.find_first_of("eE");
  const auto mantissa = s.substr(0, e);
  std::int64_t exponent = 0;
  if (e != std::string_view::npos) {
    auto digits = s.substr(e + 1);
    const auto negative = !digits.empty() && digits[0] == '-';
    if (!digits.empty() && (digits[0] == '-' || digits[0] == '+')) {
      digits.remove_prefix(1);
    }
    for (const auto c : digits) {
      // Saturate: only the sign and rough size matter.
      if (exponent < 1'000'000'000) {
        exponent = exponent * 10 + (c - '0');
      }
    }
    if (negative) {
      exponent = -exponent;
    }
  }
  const auto first = mantissa.find_first_of("123456789");
  if (first == std::string_view::npos) {
    return false;  // all zeros
  }
  const auto dot = mantissa.find('.');
  const auto integer_digits = static_cast<std::int64_t>(dot == std::string_view::npos ? mantissa.size() : dot);
  const auto position = static_cast<std::int64_t>(first);
  const auto magnitude = position < integer_digits ? integer_digits - position - 1 : integer_digits - position;
  return magnitude + exponent >= 0;
}

// Parses all of `s` as a real number. Returns false for empty text, trailing text, junk and +/-NaN.
// The result is always finite: overflow and +/-Inf clamp to [lowest, max] of `F`, underflow gives 0.
// NaN and Inf are recognized by their spelling, never by inspecting the parsed value.
template <std::floating_point F>
static bool parse_real(std::string_view s, F& out) noexcept {
  s = strip_plus(s);
  if (s.empty()) {
    return false;
  }
  F value{};
  const auto beg = s.data();
  const auto end = beg + s.size();
  const auto negative = s[0] == '-';
  const auto sign = negative ? 1u : 0u;
  if (s.size() <= sign) {
    return false;
  }
  const auto [ptr, ec] = std::from_chars(beg, end, value);
  if (ptr != end) {
    return false;
  }
  if (ec == std::errc{ 0 }) {
    const auto c = static_cast<unsigned char>(s[sign]) | 0x20u;
    if (c == 'n') {
      return false;
    }
    if (c == 'i') {
      out = negative ? std::numeric_limits<F>::lowest() : std::numeric_limits<F>::max();
      return true;
    }
    out = value;
    return true;
  }
  if (ec == std::errc::result_out_of_range) {
    if (is_overflow(s)) {
      out = negative ? std::numeric_limits<F>::lowest() : std::numeric_limits<F>::max();
    } else {
      out = F{};
    }
    return true;
  }
  return false;
}

// Copies `text` into the string alternative of `value`, reusing its capacity.
// `text` must not alias the string alternative. Caller is responsible for overlap detection.
static void store(std::variant<std::string_view, std::string>& value, std::string_view text) {
  if (const auto s = std::get_if<std::string>(&value)) {
    s->assign(text);
  } else {
    value = std::string{ text };
  }
}

// Returns false for NaN. Otherwise clamps +/-Inf to [lowest, max] of `F` and turns -0.0 into 0.0.
// Works on the bits instead of comparing values, so it holds under -ffast-math.
template <std::floating_point F>
static bool normalize_real(F& value) noexcept {
  using U = std::conditional_t<sizeof(F) == sizeof(std::uint32_t), std::uint32_t, std::uint64_t>;
  static_assert(sizeof(F) == sizeof(U));
  constexpr auto sign = static_cast<U>(U{ 1 } << (sizeof(U) * 8 - 1));
  constexpr auto inf = std::bit_cast<U>(std::numeric_limits<F>::infinity());
  const auto bits = std::bit_cast<U>(value);
  const auto magnitude = static_cast<U>(bits & ~sign);
  if (magnitude > inf) {
    return false;
  }
  if (magnitude == inf) {
    value = (bits & sign) ? std::numeric_limits<F>::lowest() : std::numeric_limits<F>::max();
  } else if (magnitude == 0) {
    value = F{};
  }
  return true;
}

// Stores the shortest digits that read back as `value`, with a '.' or an exponent so it still
// looks like a real ("90.0"). Scientific notation ("1e+05") is the starting point because it
// always has the shortest digits. Magnitudes that read better in fixed notation ("100000.0")
// are redone: zero and magnitudes with a decimal exponent from -4 through `digits10` (below
// 1e7 for float, below 1e16 for double). Fixed notation beyond that would expose the exact
// binary value ("999999986991104.0" for 1e15f) instead of the shortest digits.
template <std::floating_point F>
static void store_real(std::variant<std::string_view, std::string>& storage, F value) {
  char buf[40];
  const auto last = buf + sizeof(buf) - 2;  // room for ".0"
  auto end = std::to_chars(buf, last, value, std::chars_format::scientific).ptr;
  const auto e = std::find(buf, end, 'e');
  assert(e != end);
  int exponent = 0;
  std::from_chars(e + (e[1] == '+' ? 2 : 1), end, exponent);
  if (exponent >= -4 && exponent <= std::numeric_limits<F>::digits10) {
    end = std::to_chars(buf, last, value, std::chars_format::fixed).ptr;
    if (std::find(buf, end, '.') == end) {
      *end++ = '.';
      *end++ = '0';
    }
  }
  store(storage, std::string_view{ buf, static_cast<std::size_t>(end - buf) });
}

static constexpr std::string_view invalid_entry_name{ "=\r\n;#\0", 6 };
static constexpr std::string_view invalid_section_name{ "[]\r\n;#\0", 7 };
static constexpr std::string_view invalid_value{ "\r\n;#\0", 5 };

static bool valid_entry_name(std::string_view name) {
  if (name.empty() || name.front() == '[' || !valid_utf8(name)) {
    return false;
  }
  if (trim(name).size() != name.size()) {
    return false;
  }
  return name.find_first_of(invalid_entry_name) == std::string_view::npos;
}

static bool valid_section_name(std::string_view name) {
  if (name.empty() || !valid_utf8(name)) {
    return false;
  }
  if (trim(name).size() != name.size()) {
    return false;
  }
  return name.find_first_of(invalid_section_name) == std::string_view::npos;
}

static bool has_text(const std::vector<std::string_view>& description) {
  return std::ranges::any_of(description, [](std::string_view line) {
    return !line.empty();
  });
}

// ============================================================================
// entry view
// ============================================================================

struct entry_view::state {
  explicit state(std::vector<char> name) :
  name{ std::move(name) } {}

  state(state&& other) noexcept = default;
  state& operator=(state&& other) noexcept = default;

  state(const state& other) = delete;
  state& operator=(const state& other) = delete;

  std::vector<char> name;
  std::variant<std::string_view, std::string> value;
  std::vector<std::string_view> description;
  std::string_view comment;
};

bool entry_view::get(bool fallback) const noexcept {
  const auto s = get();
  switch (s.size()) {
  case 0:
    return fallback;
  case 2: {
    std::uint16_t v;
    std::memcpy(&v, s.data(), 2);
    v |= uint16_t{ 0x2020u };
    if (v == static_cast<uint16_t>(pack("on", 2))) {
      return true;
    }
    if (v == static_cast<uint16_t>(pack("no", 2))) {
      return false;
    }
  } break;
  case 3: {
    std::uint32_t v{};
    std::memcpy(&v, s.data(), 3);
    v |= uint32_t{ 0x00202020u };
    if (v == static_cast<uint32_t>(pack("yes", 3))) {
      return true;
    }
    if (v == static_cast<uint32_t>(pack("off", 3))) {
      return false;
    }
  } break;
  case 4: {
    std::uint32_t v;
    std::memcpy(&v, s.data(), 4);
    v |= uint32_t{ 0x20202020u };
    if (v == static_cast<uint32_t>(pack("true", 4))) {
      return true;
    }
  } break;
  case 5: {
    std::uint64_t v{};
    std::memcpy(&v, s.data(), 5);
    v |= uint64_t{ 0x00000020'20202020ull };
    if (v == pack("false", 5)) {
      return false;
    }
  } break;
  }
  if (double v; parse_real(s, v)) {
    return v != 0.0;
  }
  return fallback;
}

float entry_view::get(float fallback) const noexcept {
  float v{};
  return parse_real(get(), v) ? v : fallback;
}

double entry_view::get(double fallback) const noexcept {
  double v{};
  return parse_real(get(), v) ? v : fallback;
}

std::string_view entry_view::name() const noexcept {
  return state_ ? std::string_view{ state_->name } : std::string_view{};
}

bool entry_view::get_signed(std::int64_t& value) const noexcept {
  const auto s = strip_plus(get());
  if (!s.empty()) {
    std::int64_t v{};
    const auto beg = s.data();
    const auto end = beg + s.size();
    const auto [ptr, ec] = std::from_chars(beg, end, v);
    if (ptr == end) {
      if (ec == std::errc{ 0 }) {
        value = v;
        return true;
      }
      if (ec == std::errc::result_out_of_range) {
        // The `ptr == end` guard guarantees `s` is complete, so `s[0]` is its sign.
        // clang-format off
        value = s[0] == '-'
          ? std::numeric_limits<std::int64_t>::min()
          : std::numeric_limits<std::int64_t>::max();
        // clang-format on
        return true;
      }
    }
  }
  double v;
  if (!parse_real(s, v)) {
    return false;
  }
  v = std::round(v);
  if (v >= 0x1p63) {
    value = std::numeric_limits<std::int64_t>::max();
  } else if (v <= -0x1p63) {
    value = std::numeric_limits<std::int64_t>::min();
  } else {
    value = static_cast<std::int64_t>(v);
  }
  return true;
}

bool entry_view::get_unsigned(std::uint64_t& value) const noexcept {
  auto s = strip_plus(get());
  const auto negative = !s.empty() && s[0] == '-';
  if (negative) {
    s.remove_prefix(1);
    if (!s.empty() && (s[0] == '-' || s[0] == '+')) {
      return false;
    }
  }
  if (!s.empty()) {
    std::uint64_t v{};
    const auto beg = s.data();
    const auto end = beg + s.size();
    const auto [ptr, ec] = std::from_chars(beg, end, v);
    if (ptr == end) {
      if (ec == std::errc{ 0 } || ec == std::errc::result_out_of_range) {
        if (negative) {
          value = 0;
        } else {
          value = ec == std::errc{ 0 } ? v : std::numeric_limits<std::uint64_t>::max();
        }
        return true;
      }
    }
  }
  double v;
  if (!parse_real(s, v)) {
    return false;
  }
  if (negative) {
    value = 0;
    return true;
  }
  v = std::round(v);
  if (v <= 0.0) {
    value = 0;
  } else if (v >= 0x1p64) {
    value = std::numeric_limits<std::uint64_t>::max();
  } else {
    value = static_cast<std::uint64_t>(v);
  }
  return true;
}

std::string_view entry_view::get() const noexcept {
  if (!state_) {
    return {};
  }
  if (const auto sv = std::get_if<std::string_view>(&state_->value)) {
    return *sv;
  }
  if (const auto s = std::get_if<std::string>(&state_->value)) {
    return *s;
  }
  return {};
}

// ============================================================================
// entry
// ============================================================================

bool entry::set(bool value) {
  if (!state_) {
    return false;
  }
  if (const auto sv = std::get_if<std::string_view>(&state_->value)) {
    *sv = value ? true_text : false_text;
  } else if (const auto s = std::get_if<std::string>(&state_->value)) {
    *s = value ? true_text : false_text;
  }
  return true;
}

bool entry::set(float value) {
  if (!state_) {
    return false;
  }
  if (!normalize_real(value)) {
    clear();
    return true;
  }
  store_real(state_->value, value);
  return true;
}

bool entry::set(double value) {
  if (!state_) {
    return false;
  }
  if (!normalize_real(value)) {
    clear();
    return true;
  }
  store_real(state_->value, value);
  return true;
}

bool entry::set(std::string value) {
  if (!state_ || (!value.empty() && !valid_utf8(value))) {
    return false;
  }
  const auto s = trim(value);
  if (s.find_first_of(invalid_value) != std::string_view::npos) {
    return false;
  }
  if (s.empty()) {
    if (const auto sv = std::get_if<std::string_view>(&state_->value)) {
      *sv = {};
    } else if (const auto str = std::get_if<std::string>(&state_->value)) {
      str->clear();
    }
    return true;
  }
  const auto offset = static_cast<std::size_t>(s.data() - value.data());
  const auto length = s.size();
  if (offset != 0) {
    value.erase(0, offset);
  }
  value.resize(length);
  state_->value = std::move(value);
  return true;
}

bool entry::set(std::string_view value) {
  if (!state_ || (!value.empty() && !valid_utf8(value))) {
    return false;
  }
  const auto s = trim(value);
  if (s.find_first_of(invalid_value) != std::string_view::npos) {
    return false;
  }
  if (s.empty()) {
    if (const auto sv = std::get_if<std::string_view>(&state_->value)) {
      *sv = {};
    } else if (const auto str = std::get_if<std::string>(&state_->value)) {
      str->clear();
    }
    return true;
  }
  if (const auto v = std::get_if<std::string>(&state_->value)) {
    const auto vbeg = v->data();
    const auto vend = vbeg + v->size();
    const auto sbeg = s.data();
    const auto send = sbeg + s.size();
    if (std::less<const char*>{}(sbeg, vend) && std::less<const char*>{}(vbeg, send)) {
      const std::string copy{ s };
      store(state_->value, copy);
      return true;
    }
  }
  store(state_->value, s);
  return true;
}

bool entry::set(const char* value) {
  return value ? set(std::string_view{ value }) : clear();
}

bool entry::clear() noexcept {
  if (!state_) {
    return false;
  }
  // Clear value using only noexcept functions.
  if (const auto sv = std::get_if<std::string_view>(&state_->value)) {
    *sv = {};
  } else if (const auto s = std::get_if<std::string>(&state_->value)) {
    s->clear();
  }
  return true;
}

void entry::set_signed(std::int64_t value) {
  char v[24];
  const auto end = std::to_chars(v, v + sizeof(v), value).ptr;
  store(state_->value, std::string_view{ v, static_cast<std::size_t>(end - v) });
}

void entry::set_unsigned(std::uint64_t value) {
  char v[24];
  const auto end = std::to_chars(v, v + sizeof(v), value).ptr;
  store(state_->value, std::string_view{ v, static_cast<std::size_t>(end - v) });
}

// ============================================================================
// section view
// ============================================================================

struct section_view::state {
  explicit state(std::vector<char> name) :
  name{ std::move(name) } {}

  state(state&& other) noexcept = default;
  state& operator=(state&& other) noexcept = default;

  state(const state& other) = delete;
  state& operator=(const state& other) = delete;

  std::vector<char> name;
  std::vector<entry_view::state> entries;
  std::unordered_map<std::string_view, std::size_t> index;
  std::vector<std::string_view> description;
  std::string_view comment;
};

bool section_view::contains(std::string_view name) const {
  if (!state_) {
    return {};
  }
  return find_name(state_->index, name) != state_->index.end();
}

entry_view section_view::find(std::string_view name) const {
  if (!state_) {
    return {};
  }
  if (const auto it = find_name(state_->index, name); it != state_->index.end()) {
    return entry_view{ &state_->entries[it->second] };
  }
  return {};
}

std::string_view section_view::name() const noexcept {
  return state_ ? std::string_view{ state_->name } : std::string_view{};
}

// ============================================================================
// section
// ============================================================================

entry section::find(std::string_view name) {
  if (!state_) {
    return {};
  }
  if (const auto it = find_name(state_->index, name); it != state_->index.end()) {
    return entry{ &state_->entries[it->second] };
  }
  return {};
}

bool section::remove(std::string_view name) {
  if (!state_) {
    return false;
  }
  if (const auto it = find_name(state_->index, name); it != state_->index.end()) {
    const auto i = it->second;
    state_->index.erase(it);
    state_->entries.erase(state_->entries.begin() + static_cast<std::ptrdiff_t>(i));
    for (auto& entry : state_->index) {
      if (entry.second > i) {
        --entry.second;
      }
    }
  }
  return true;
}

bool section::clear() {
  if (!state_) {
    return false;
  }
  state_->entries.clear();
  state_->index.clear();
  return true;
}

entry section::add(std::string_view name) {
  if (!state_ || !valid_entry_name(name)) {
    return {};
  }
  std::vector<char> lower{ name.data(), name.data() + name.size() };
  std::transform(lower.data(), lower.data() + lower.size(), lower.data(), lower_ascii);
  name = std::string_view{ lower.data(), lower.size() };
  const auto i = state_->entries.size();
  auto& e = state_->entries.emplace_back(std::move(lower));
  state_->index[std::string_view{ e.name }] = i;
  return entry{ &e };
}

// ============================================================================
// config
// ============================================================================

struct config::state {
  section_view::state root{ {} };
  std::vector<section_view::state> sections;
  std::unordered_map<std::string_view, std::size_t> index;
  std::vector<char> data;
};

config::config() :
state_{ std::make_unique<state>() } {}

config::config(config&& other) noexcept = default;
config& config::operator=(config&& other) noexcept = default;

config::~config() = default;

bool config::contains(std::string_view name) const {
  if (!state_) {
    return {};
  }
  return name.empty() || find_name(state_->index, name) != state_->index.end();
}

section_view config::find(std::string_view name) const {
  if (!state_) {
    return {};
  }
  if (name.empty()) {
    return section_view{ &state_->root };
  }
  if (const auto it = find_name(state_->index, name); it != state_->index.end()) {
    return section_view{ &state_->sections[it->second] };
  }
  return {};
}

section config::find(std::string_view name) {
  if (!state_) {
    return {};
  }
  if (name.empty()) {
    return section{ &state_->root };
  }
  if (const auto it = find_name(state_->index, name); it != state_->index.end()) {
    return section{ &state_->sections[it->second] };
  }
  return {};
}

bool config::remove(std::string_view name) {
  if (!state_) {
    return false;
  }
  if (name.empty()) {
    state_->root.entries.clear();
    state_->root.index.clear();
    state_->root.description.clear();
    state_->root.comment = {};
    return true;
  }
  if (const auto it = find_name(state_->index, name); it != state_->index.end()) {
    const auto i = it->second;
    state_->index.erase(it);
    state_->sections.erase(state_->sections.begin() + static_cast<std::ptrdiff_t>(i));
    for (auto& entry : state_->index) {
      if (entry.second > i) {
        --entry.second;
      }
    }
  }
  return true;
}

void config::clear() {
  state_ = std::make_unique<state>();
}

section config::add(std::string_view name) {
  if (!state_ || !valid_section_name(name)) {
    return {};
  }
  std::vector<char> lower{ name.data(), name.data() + name.size() };
  std::transform(lower.data(), lower.data() + lower.size(), lower.data(), lower_ascii);
  name = std::string_view{ lower.data(), lower.size() };
  const auto i = state_->sections.size();
  auto& e = state_->sections.emplace_back(std::move(lower));
  state_->index[std::string_view{ e.name }] = i;
  return section{ &e };
}

// ============================================================================
// io helper functions
// ============================================================================

static std::error_code file_error() noexcept {
  return errno != 0 ? std::error_code{ errno, std::generic_category() } : std::make_error_code(std::errc::io_error);
}

// ============================================================================
// config::load
// ============================================================================

std::error_code config::load(std::istream& is, std::streampos size) {
  auto s = std::make_unique<state>();
  if (size == 0) {
    state_ = std::move(s);
    return {};
  }
  if (!is) {
    return std::make_error_code(std::errc::io_error);
  }
  if (size > 0) {
    s->data.resize(static_cast<std::size_t>(size));
    is.read(s->data.data(), size);
    if (is.bad() || is.gcount() != static_cast<std::streamsize>(size)) {
      return std::make_error_code(std::errc::io_error);
    }
  } else {
    constexpr auto chunk_size = 64uz * 1'024;
    auto total_read = 0uz;
    while (is) {
      s->data.resize(total_read + chunk_size);
      is.read(s->data.data() + total_read, chunk_size);
      if (is.bad()) {
        return std::make_error_code(std::errc::io_error);
      }
      const auto bytes_read = static_cast<std::size_t>(is.gcount());
      total_read += bytes_read;
      if (bytes_read < chunk_size) {
        break;
      }
    }
    s->data.resize(total_read);
  }

  std::string_view data{ s->data };
  if (data.empty()) {
    state_ = std::move(s);
    return {};
  }
  if (data.size() >= 2 && ((data[0] == '\xFF' && data[1] == '\xFE') || (data[0] == '\xFE' && data[1] == '\xFF'))) {
    return make_error_code(errc::invalid_encoding);
  }
  if (data.size() >= 4 && data[0] == '\0' && data[1] == '\0' && data[2] == '\xFE' && data[3] == '\xFF') {
    return make_error_code(errc::invalid_encoding);
  }
  if (data.size() >= 3 && data[0] == '\xEF' && data[1] == '\xBB' && data[2] == '\xBF') {
    data.remove_prefix(3);
  }

  constexpr auto make_name = [](std::string_view name) -> std::vector<char> {
    std::vector<char> lower{ name.data(), name.data() + name.size() };
    std::transform(lower.data(), lower.data() + lower.size(), lower.data(), lower_ascii);
    return lower;
  };

  auto skip = false;
  auto skip_comments = false;
  auto at_start = true;
  auto section = &s->root;
  std::vector<std::string_view> description;
  const auto parse = [&](std::string_view line) {
    // Parse empty line.
    if (line.empty()) {
      if (at_start && has_text(description)) {
        s->root.description = std::move(description);
        at_start = false;
      }
      description.clear();
      skip_comments = false;
      return;
    }

    // Parse comment line.
    // Comments inside a skipped section can still describe the next valid section.
    if (line[0] == '#' || line[0] == ';') {
      if (skip_comments) {
        return;
      }
      const auto comment = line.substr(1);
      if (!valid_utf8(comment)) {
        description.clear();
        skip_comments = true;
        return;
      }
      description.emplace_back(comment);
      return;
    }

    at_start = false;
    if (skip && line[0] != '[') {
      description.clear();
      skip_comments = false;
      return;
    }
    skip_comments = false;

    // Parse in-line comment.
    auto text = line;
    auto comment = std::string_view{};
    if (const auto pos = text.find_first_of("#;"); pos != std::string_view::npos) {
      comment = line.substr(pos + 1);
      text = line.substr(0, pos);
      if (const auto end = text.find_last_not_of(" \t\f\b\v"); end != std::string_view::npos) {
        text = text.substr(0, end + 1);
      } else {
        text = {};
      }
    }
    if (!valid_utf8(text)) {
      description.clear();
      if (line[0] == '[') {
        skip = true;
      }
      return;
    }
    if (!comment.empty() && !valid_utf8(comment)) {
      comment = {};
    }

    // Parse section header.
    if (line[0] == '[') {
      skip = false;
      if (text.size() < 2 || text.back() != ']') {
        description.clear();
        skip = true;
        return;
      }
      text = trim(text.substr(1, text.size() - 2));
      if (text.empty()) {
        description.clear();
        skip = true;
        return;
      }
      auto name = make_name(trim(text));
      const std::string_view name_sv{ name };
      if (!valid_section_name(name_sv)) {
        description.clear();
        skip = true;
        return;
      }
      if (const auto it = s->index.find(name_sv); it == s->index.end()) {
        s->index[name_sv] = s->sections.size();
        section = &s->sections.emplace_back(std::move(name));
      } else {
        section = &s->sections[it->second];
      }
      if (section->description.empty() && has_text(description)) {
        section->description = std::move(description);
      }
      if (section->comment.empty()) {
        section->comment = comment;
      }
      description.clear();
      return;
    }

    // Parse section entry.
    const auto mid = text.find('=');
    if (mid == 0 || mid == std::string_view::npos) {
      description.clear();
      return;
    }
    const auto value = trim(text.substr(mid + 1));
    text = trim(text.substr(0, mid));
    if (text.empty()) {
      description.clear();
      return;
    }
    auto name = make_name(text);
    const std::string_view name_sv{ name };
    if (!valid_entry_name(name_sv)) {
      description.clear();
      return;
    }
    entry_view::state* e = nullptr;
    if (const auto it = section->index.find(name_sv); it == section->index.end()) {
      section->index[name_sv] = section->entries.size();
      e = &section->entries.emplace_back(std::move(name));
    } else {
      e = &section->entries[it->second];
    }
    e->value = value;
    if (e->description.empty() && has_text(description)) {
      e->description = std::move(description);
    }
    if (e->comment.empty()) {
      e->comment = comment;
    }
    description.clear();
  };

  while (!data.empty()) {
    constexpr std::string_view eol{ "\r\n", 2 };
    const auto end = data.find_first_of(eol);
    parse(trim(data.substr(0, end)));
    if (end == std::string_view::npos) {
      break;
    }
    if (data[end] == '\r' && end + 1 < data.size() && data[end + 1] == '\n') {
      data.remove_prefix(end + 2);
    } else {
      data.remove_prefix(end + 1);
    }
  }
  if (at_start && has_text(description)) {
    s->root.description = std::move(description);
  }
  state_ = std::move(s);
  return {};
}

std::error_code config::load(const std::filesystem::path& filename) noexcept {
  try {
    // Using `FILE` to avoid `std::ifstream` seek/tell failures seen
    // with Clang for MinGW (UCRT) when the executable runs through WSL2.
    std::unique_ptr<std::FILE, int (*)(FILE*)> file{
#ifdef _WIN32
      _wfopen(filename.c_str(), L"rb"),
#else
      std::fopen(filename.c_str(), "rb"),
#endif
      std::fclose,
    };
    if (!file) {
      return file_error();
    }
    if (std::fseek(file.get(), 0, SEEK_END) != 0) {
      return file_error();
    }
    const auto size = std::ftell(file.get());
    if (size < 0) {
      return file_error();
    }
    if (static_cast<std::size_t>(size) > file_size) {
      return std::make_error_code(std::errc::value_too_large);
    }
    if (std::fseek(file.get(), 0, SEEK_SET) != 0) {
      return file_error();
    }
    std::string data(static_cast<std::size_t>(size), '\0');
    std::size_t total = 0;
    while (total < data.size()) {
      const auto n = std::fread(data.data() + total, 1, data.size() - total, file.get());
      total += n;
      if (n == 0) {
        return std::ferror(file.get()) != 0 ? file_error() : std::make_error_code(std::errc::io_error);
      }
    }
    if (std::fclose(file.release()) != 0) {
      return file_error();
    }
    std::istringstream ss{ std::move(data) };
    return load(ss, static_cast<std::streampos>(size));
  }
  catch (const std::bad_alloc& e) {
    return std::make_error_code(std::errc::not_enough_memory);
  }
  catch (const std::length_error&) {
    return std::make_error_code(std::errc::value_too_large);
  }
  catch (const std::system_error& e) {
    return e.code();
  }
  catch (...) {
    return make_error_code(errc::internal);
  }
}

// ============================================================================
// config::save
// ============================================================================

std::error_code config::save(std::ostream& os, const format& options) const {
  if (!state_) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (!os) {
    return std::make_error_code(std::errc::io_error);
  }

  const auto value_text = [](const auto& value) noexcept {
    if (const auto v = std::get_if<std::string_view>(&value)) {
      return *v;
    }
    if (const auto v = std::get_if<std::string>(&value)) {
      return std::string_view{ *v };
    }
    return std::string_view{};
  };

  const auto length = [](const auto& value) {
    return value.empty() ? 0uz : display_width(std::string_view{ value.data(), value.size() });
  };

  struct section_item {
    const section_view::state* state{};
    std::size_t width{};
    std::size_t pad{};
  };

  struct entry_item {
    const entry_view::state* state{};
    std::size_t width{};
    std::size_t pad{};
  };

  enum class kind { blank, comment, section, entry };
  using line = std::variant<std::monostate, std::string_view, section_item, entry_item>;

  auto last = kind::blank;
  std::vector<line> lines;
  const auto push = [&](auto&& value) {
    lines.emplace_back(std::forward<decltype(value)>(value));
    last = static_cast<kind>(lines.back().index());
  };

  const auto blank_before_block = [&] {
    if (last != kind::blank && last != kind::comment && last != kind::section) {
      push(std::monostate{});
    }
  };

  const auto ensure_blank = [&] {
    if (last != kind::blank) {
      push(std::monostate{});
    }
  };

  const auto add_entry = [&](const entry_view::state& e) {
    const auto described = options.comments && !e.description.empty();
    if (described) {
      ensure_blank();
      std::ranges::for_each(e.description, push);
    }
    push(entry_item{ &e });
    if (described) {
      push(std::monostate{});
    }
  };

  const auto add_section = [&](const section_view::state& s) {
    if (options.comments && !s.description.empty()) {
      ensure_blank();
      std::ranges::for_each(s.description, push);
    } else if (!s.entries.empty()) {
      ensure_blank();
    } else {
      blank_before_block();
    }
    push(section_item{ &s });
    std::ranges::for_each(s.entries, add_entry);
  };

  if (options.comments) {
    std::ranges::for_each(state_->root.description, push);
    if (!state_->root.description.empty()) {
      push(std::monostate{});
    }
  }
  std::ranges::for_each(state_->root.entries, add_entry);
  std::ranges::for_each(state_->sections, add_section);

  while (!lines.empty() && lines.back().index() == 0) {
    lines.pop_back();
  }

  if (options.comments) {
    std::size_t widest{};
    std::vector<std::size_t> block;
    const auto flush = [&] {
      for (const auto i : block) {
        auto& line = lines[i];
        if (auto s = std::get_if<section_item>(&line)) {
          s->pad = s->width < widest ? widest - s->width + 2 : 2;
        } else {
          auto& e = std::get<entry_item>(line);
          e.pad = e.width < widest ? widest - e.width + 2 : 2;
        }
      }
      block.clear();
      widest = 0;
    };

    for (std::size_t i = 0, size = lines.size(); i < size; ++i) {
      auto& line = lines[i];
      if (line.index() < 2) {
        flush();
        continue;
      }
      if (auto s = std::get_if<section_item>(&line)) {
        s->width = length(s->state->name) + 2;
        if (s->width <= alignment) {
          widest = std::max(widest, s->width);
        }
      } else {
        auto& e = std::get<entry_item>(line);
        const auto value = value_text(e.state->value);
        e.width = length(e.state->name) + 2 + (value.empty() ? 0 : 1 + length(value));
        if (e.width <= alignment) {
          widest = std::max(widest, e.width);
        }
      }
      block.emplace_back(i);
    }

    flush();
  }

  if (options.bom) {
    os.write("\xEF\xBB\xBF", 3);
  }

  auto first = true;
  const std::string_view eol{ options.crlf ? "\r\n" : "\n" };
  const auto append_inline = [&](std::size_t pad, std::string_view comment) {
    if (!comment.empty()) {
      for (std::size_t i = 0; i < pad; ++i) {
        os.put(' ');
      }
      os.put(';');
      os.write(comment.data(), static_cast<std::streamsize>(comment.size()));
    }
  };

  for (const auto& line : lines) {
    if (!first) {
      os.write(eol.data(), static_cast<std::streamsize>(eol.size()));
    }
    first = false;
    switch (static_cast<kind>(line.index())) {
    case kind::blank:
      break;
    case kind::comment: {
      const auto text = std::get<std::string_view>(line);
      os.put('#');
      os.write(text.data(), static_cast<std::streamsize>(text.size()));
    } break;
    case kind::section: {
      const auto& s = std::get<section_item>(line);
      os.put('[');
      os.write(s.state->name.data(), static_cast<std::streamsize>(s.state->name.size()));
      os.put(']');
      if (options.comments) {
        append_inline(s.pad, s.state->comment);
      }
    } break;
    case kind::entry: {
      const auto& e = std::get<entry_item>(line);
      os.write(e.state->name.data(), static_cast<std::streamsize>(e.state->name.size()));
      os.write(" =", 2);
      if (const auto value = value_text(e.state->value); !value.empty()) {
        os.put(' ');
        os.write(value.data(), static_cast<std::streamsize>(value.size()));
      }
      if (options.comments) {
        append_inline(e.pad, e.state->comment);
      }
    } break;
    }
  }

  if (!lines.empty()) {
    os.write(eol.data(), static_cast<std::streamsize>(eol.size()));
  }
  return os ? std::error_code{} : std::make_error_code(std::errc::io_error);
}

std::error_code config::save(const std::filesystem::path& filename, const format& options) const noexcept {
  if (!state_) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  try {
    std::ostringstream ss;
    if (const auto ec = save(ss, options)) {
      return ec;
    }
    const auto data = std::move(ss).str();
    if (data.size() > file_size) {
      return std::make_error_code(std::errc::value_too_large);
    }

    // Using `FILE` instead of `std::ofstream` for consistency with `config::load`.
    std::unique_ptr<std::FILE, int (*)(FILE*)> file{
#ifdef _WIN32
      _wfopen(filename.c_str(), L"wb"),
#else
      std::fopen(filename.c_str(), "wb"),
#endif
      std::fclose,
    };
    if (!file) {
      return file_error();
    }

    std::size_t total = 0;
    while (total < data.size()) {
      const auto n = std::fwrite(data.data() + total, 1, data.size() - total, file.get());
      total += n;
      if (n == 0) {
        return file_error();
      }
    }
    if (std::fflush(file.get()) != 0) {
      return file_error();
    }
    if (std::fclose(file.release()) != 0) {
      return file_error();
    }
  }
  catch (const std::bad_alloc& e) {
    return std::make_error_code(std::errc::not_enough_memory);
  }
  catch (const std::length_error&) {
    return std::make_error_code(std::errc::value_too_large);
  }
  catch (const std::system_error& e) {
    return e.code();
  }
  catch (...) {
    return make_error_code(errc::internal);
  }
  return {};
}

}  // namespace ini
