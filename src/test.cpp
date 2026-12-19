#define DOCTEST_CONFIG_IMPLEMENT
#if defined(_MSC_VER) && !defined(__clang__)
#define DOCTEST_CONFIG_USE_STD_HEADERS
#endif
#include "doctest.h"
import ini;
import std;

// NOLINTBEGIN(misc-const-correctness)

using namespace std::literals;

static std::filesystem::path directory{ ".test" };
static constexpr ini::config::format compact_format{ .comments = false };
static constexpr ini::config::format comments_format{ .comments = true };

class text {
public:
  explicit text(std::span<const std::string_view> lines) {
    if (auto it = lines.begin(); it != lines.end()) {
      text_.append(*it);
      for (++it; it != lines.end(); ++it) {
        text_.push_back('\n');
        text_.append(*it);
      }
      if (!text_.empty()) {
        text_.push_back('\n');
      }
    }
  }

  text(std::initializer_list<std::string_view> lines) :
  text(std::span<const std::string_view>{ lines.begin(), lines.end() }) {}

  std::string_view view() const {
    return text_;
  }

  const char* data() const {
    return text_.data();
  }

  std::size_t size() const {
    return text_.size();
  }

  const std::string& str() const {
    return text_;
  }

  template <class T>
  bool operator==(const T& v) const {
    return text_ == v;
  }

private:
  std::string text_;
};

class file {
public:
  explicit file(std::span<const std::string_view> lines) {
    try {
      if (auto it = lines.begin(); it != lines.end()) {
        path_ = directory / *it;
        if (++it != lines.end()) {
          std::ofstream os;
          os.exceptions(std::ios::badbit | std::ios::failbit);
          os.open(*path_, std::ios::binary | std::ios::trunc);
          const text file_text{ lines.subspan(1) };
          os.write(file_text.data(), static_cast<std::streamsize>(file_text.size()));
        }
      }
    }
    catch (...) {
      remove();
      throw;
    }
  }

  file(std::initializer_list<std::string_view> lines) :
  file(std::span<const std::string_view>{ lines.begin(), lines.end() }) {}

  file(const file& other) = delete;
  file& operator=(const file& other) = delete;

  ~file() {
    remove();
  }

  std::filesystem::path path(std::source_location sl = {}) const {
    if (!path_) {
      throw std::runtime_error{ std::format("{}:{} file::path on missing file.", sl.file_name(), sl.line()) };
    }
    return *path_;
  }

  std::string read(std::source_location sl = {}) const {
    if (!path_) {
      throw std::runtime_error{ std::format("{}:{} file::read on missing file.", sl.file_name(), sl.line()) };
    }
    std::ifstream is;
    is.exceptions(std::ios::badbit | std::ios::failbit);
    is.open(*path_, std::ios::binary);
    auto buffer = is.rdbuf();
    if (!buffer) {
      throw std::runtime_error{ std::format("{}:{} file::read failed to get rdbuf", sl.file_name(), sl.line()) };
    }
    std::string content;
    char chunk[8'192];
    std::streamsize count;
    while ((count = buffer->sgetn(chunk, sizeof(chunk))) > 0) {
      content.append(std::string_view{ chunk, static_cast<std::size_t>(count) });
    }
    if (buffer->sgetc() != std::char_traits<char>::eof()) {
      throw std::runtime_error{ std::format("{}:{} file::read failed to reach eof", sl.file_name(), sl.line()) };
    }
    content.shrink_to_fit();
    return content;
  }

  void remove() noexcept {
    if (const auto path = std::exchange(path_, std::nullopt)) {
      std::error_code ec;
      std::filesystem::remove(*path, ec);
    }
  }

private:
  std::optional<std::filesystem::path> path_;
};

TEST_CASE("entry") {
  ini::config c;
  auto e = c["test"]["test"];

  SUBCASE("get bool") {
    e.set("true");
    CHECK_MESSAGE(e.get(false), "true");
    e.set("TRUE");
    CHECK_MESSAGE(e.get(false), "TRUE");
    e.set("yes");
    CHECK_MESSAGE(e.get(false), "yes");
    e.set("ON");
    CHECK_MESSAGE(e.get(false), "ON");

    e.set("false");
    CHECK_MESSAGE(!e.get(true), "false");
    e.set("FA LSE");
    CHECK_MESSAGE(e.get(true), "invalid false word fallback true");
    CHECK_MESSAGE(!e.get(false), "invalid false word fallback false");
    e.set("FALSE");
    CHECK_MESSAGE(!e.get(true), "FALSE");
    e.set("no");
    CHECK_MESSAGE(!e.get(true), "no");
    e.set("OFF");
    CHECK_MESSAGE(!e.get(true), "OFF");

    e.set("1");
    CHECK_MESSAGE(e.get(false), "integer 1");
    e.set("0");
    CHECK_MESSAGE(!e.get(true), "integer 0");
    e.set("-1");
    CHECK_MESSAGE(e.get(false), "-1");
    e.set("2");
    CHECK_MESSAGE(e.get(false), "2");
    e.set("0.0");
    CHECK_MESSAGE(!e.get(true), "0.0");
    e.set("-0.0");
    CHECK_MESSAGE(!e.get(true), "-0.0");
    e.set("-0");
    CHECK_MESSAGE(!e.get(true), "-0");
    e.set("1e3");
    CHECK_MESSAGE(e.get(false), "1e3");
    e.set("inf");
    CHECK_MESSAGE(e.get(false), "inf");
    e.set("-inf");
    CHECK_MESSAGE(e.get(false), "-inf");

    e.set("inf");
    CHECK_MESSAGE(e.get(0.0f) == std::numeric_limits<float>::max(), "float inf parse");
    CHECK_MESSAGE(e.get(0.0) == std::numeric_limits<double>::max(), "double inf parse");
    e.set("-inf");
    CHECK_MESSAGE(e.get(0.0f) == std::numeric_limits<float>::lowest(), "float -inf parse");
    CHECK_MESSAGE(e.get(0.0) == std::numeric_limits<double>::lowest(), "double -inf parse");
    e.set("nan");
    CHECK_MESSAGE(e.get(true), "string NaN fallback true");
    CHECK_MESSAGE(!e.get(false), "string NaN fallback false");
    e.set("++5");
    CHECK_MESSAGE(e.get(true), "double plus fallback true");
    CHECK_MESSAGE(!e.get(false), "double plus fallback false");
    e.set("--5");
    CHECK_MESSAGE(e.get(true), "double minus fallback true");
    CHECK_MESSAGE(!e.get(false), "double minus fallback false");
    e.set("-+5");
    CHECK_MESSAGE(e.get(true), "mixed sign fallback true");
    CHECK_MESSAGE(!e.get(false), "mixed sign fallback false");
    e.set("maybe");
    CHECK_MESSAGE(e.get(true), "invalid word fallback true");
    CHECK_MESSAGE(!e.get(false), "invalid word fallback false");
    e.set("");
    CHECK_MESSAGE(e.get(true), "bool empty fallback true");
    CHECK_MESSAGE(!e.get(false), "bool empty fallback false");
    e.set(std::numeric_limits<double>::quiet_NaN());
    CHECK_MESSAGE(e.get(true), "NaN value fallback true");
    CHECK_MESSAGE(!e.get(false), "NaN value fallback false");
    e.set(0.0);
    CHECK_MESSAGE(!e.get(true), "double zero");
    e.set(1.0);
    CHECK_MESSAGE(e.get(false), "double nonzero");
  }

  SUBCASE("get integer") {
    e.set("42");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == 42, "signed integer");
    e.set("+42");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == 42, "signed plus integer");
    e.set("-42");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == -42, "signed negative integer");
    e.set("1.5");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == 2, "round 1.5");
    e.set("2.5");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == 3, "round 2.5");
    e.set("-1.5");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == -2, "round -1.5");
    e.set("-2.5");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == -3, "round -2.5");
    e.set("1e3");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == 1'000, "integer exponent");
    e.set("1e-3");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == 0, "integer negative exponent");
    e.set("++5");
    CHECK_MESSAGE(e.get(std::int64_t{ 7 }) == 7, "signed double plus fallback");
    CHECK_MESSAGE(e.get(std::uint64_t{ 9 }) == 9, "unsigned double plus fallback");
    e.set("--5");
    CHECK_MESSAGE(e.get(std::int64_t{ 7 }) == 7, "signed double minus fallback");
    CHECK_MESSAGE(e.get(std::uint64_t{ 9 }) == 9, "unsigned double minus fallback");
    e.set("-+5");
    CHECK_MESSAGE(e.get(std::int64_t{ 7 }) == 7, "signed mixed sign fallback");
    CHECK_MESSAGE(e.get(std::uint64_t{ 9 }) == 9, "unsigned mixed sign fallback");
    e.set("999");
    CHECK_MESSAGE(e.get(std::int8_t{ 0 }) == std::numeric_limits<std::int8_t>::max(), "int8 high clamp");
    CHECK_MESSAGE(e.get(std::uint8_t{ 0 }) == std::numeric_limits<std::uint8_t>::max(), "uint8 high clamp");
    e.set("-999");
    CHECK_MESSAGE(e.get(std::int8_t{ 0 }) == std::numeric_limits<std::int8_t>::min(), "int8 low clamp");
    e.set("-1");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == 0, "negative unsigned integer");
    e.set("-1.5");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == 0, "negative unsigned fraction");
    e.set("-1e3");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == 0, "negative unsigned exponent");
    e.set("-1e20");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == 0, "negative unsigned overflow");
    e.set("18446744073709551615");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == std::numeric_limits<std::uint64_t>::max(), "uint64 max");
    e.set("-9223372036854775808");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == std::numeric_limits<std::int64_t>::min(), "int64 min");
    e.set("9223372036854775808");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == std::numeric_limits<std::int64_t>::max(), "int64 overflow clamp");
    e.set("-9223372036854775809");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == std::numeric_limits<std::int64_t>::min(), "int64 underflow clamp");
    e.set("nan");
    CHECK_MESSAGE(e.get(std::int64_t{ 7 }) == 7, "integer NaN fallback one");
    CHECK_MESSAGE(e.get(std::int64_t{ 9 }) == 9, "integer NaN fallback two");
    CHECK_MESSAGE(e.get(std::uint64_t{ 7 }) == 7, "unsigned NaN fallback one");
    CHECK_MESSAGE(e.get(std::uint64_t{ 9 }) == 9, "unsigned NaN fallback two");
    e.set("");
    CHECK_MESSAGE(e.get(std::int64_t{ 7 }) == 7, "integer empty fallback one");
    CHECK_MESSAGE(e.get(std::int64_t{ 9 }) == 9, "integer empty fallback two");
    CHECK_MESSAGE(e.get(std::uint64_t{ 7 }) == 7, "unsigned empty fallback one");
    CHECK_MESSAGE(e.get(std::uint64_t{ 9 }) == 9, "unsigned empty fallback two");
  }

  SUBCASE("get real") {
    e.set("1.5");
    CHECK_MESSAGE(e.get(0.0f) == 1.5f, "float 1.5");
    CHECK_MESSAGE(e.get(0.0) == 1.5, "double 1.5");
    e.set("+1.5");
    CHECK_MESSAGE(e.get(0.0f) == 1.5f, "float leading plus");
    CHECK_MESSAGE(e.get(0.0) == 1.5, "double leading plus");
    e.set("-1.5");
    CHECK_MESSAGE(e.get(0.0f) == -1.5f, "float negative");
    CHECK_MESSAGE(e.get(0.0) == -1.5, "double negative");
    e.set("1e3");
    CHECK_MESSAGE(e.get(0.0f) == 1000.0f, "float exponent");
    CHECK_MESSAGE(e.get(0.0) == 1000.0, "double exponent");
    e.set("1e-3");
    CHECK_MESSAGE(e.get(0.0f) == 0.001f, "float negative exponent");
    CHECK_MESSAGE(e.get(0.0) == 0.001, "double negative exponent");
    e.set("1e999");
    CHECK_MESSAGE(e.get(0.0f) == std::numeric_limits<float>::max(), "float overflow clamp");
    CHECK_MESSAGE(e.get(0.0) == std::numeric_limits<double>::max(), "double overflow clamp");
    e.set("-1e999");
    CHECK_MESSAGE(e.get(0.0f) == std::numeric_limits<float>::lowest(), "float negative overflow clamp");
    CHECK_MESSAGE(e.get(0.0) == std::numeric_limits<double>::lowest(), "double negative overflow clamp");
    e.set("1e-999");
    CHECK_MESSAGE(e.get(0.0f) == 0.0f, "float underflow");
    CHECK_MESSAGE(e.get(0.0) == 0.0, "double underflow");
    e.set("nan");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "float NaN fallback one");
    CHECK_MESSAGE(e.get(2.0f) == 2.0f, "float NaN fallback two");
    CHECK_MESSAGE(e.get(1.0) == 1.0, "double NaN fallback one");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "double NaN fallback two");
    e.set("1.5x");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "float trailing text fallback one");
    CHECK_MESSAGE(e.get(2.0f) == 2.0f, "float trailing text fallback two");
    CHECK_MESSAGE(e.get(1.0) == 1.0, "double trailing text fallback one");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "double trailing text fallback two");
    e.set("++5");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "float double plus fallback one");
    CHECK_MESSAGE(e.get(2.0f) == 2.0f, "float double plus fallback two");
    CHECK_MESSAGE(e.get(1.0) == 1.0, "double double plus fallback one");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "double double plus fallback two");
    e.set("--1.5");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "float double minus fallback one");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "double double minus fallback");
    e.set("-+1.5");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "float mixed sign fallback one");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "double mixed sign fallback");
    e.set("+-1.5");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "float double sign fallback one");
    CHECK_MESSAGE(e.get(2.0f) == 2.0f, "float double sign fallback two");
    CHECK_MESSAGE(e.get(1.0) == 1.0, "double double sign fallback one");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "double double sign fallback two");
    e.set("");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "float empty fallback one");
    CHECK_MESSAGE(e.get(2.0f) == 2.0f, "float empty fallback two");
    CHECK_MESSAGE(e.get(1.0) == 1.0, "double empty fallback one");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "double empty fallback two");
  }

  SUBCASE("get string") {
    e.set("  hello  "sv);
    CHECK_MESSAGE(e.get() == "hello", "set trims whitespace");
    e.set("world"s);
    CHECK_MESSAGE(e.get() == "world", "set string");
    e.set("alpha");
    CHECK_MESSAGE(e.get() == "alpha", "set const char");
    e.set("  ");
    CHECK_MESSAGE(e.get().empty(), "whitespace-only value");
    e.set(std::string_view{});
    CHECK_MESSAGE(e.get().empty(), "empty string view");
    e.set(static_cast<const char*>(nullptr));
    CHECK_MESSAGE(e.get().empty(), "null pointer clears");
    e.set(true);
    CHECK_MESSAGE(e.get() == "true", "bool true text");
    e.set(false);
    CHECK_MESSAGE(e.get() == "false", "bool false text");
    e.set(42);
    CHECK_MESSAGE(e.get() == "42", "integer text");
    e.set(-42);
    CHECK_MESSAGE(e.get() == "-42", "negative integer text");
    e.set("abcdef"s);
    const auto view = e.get();
    e.set(view);
    CHECK_MESSAGE(e.get() == "abcdef", "overlapping whole view");
    e.set(e.get().substr(1, 3));
    CHECK_MESSAGE(e.get() == "bcd", "overlapping subview");
    e.set(std::string_view{});
    CHECK_MESSAGE(e.get().empty(), "empty view clears string");
    CHECK_MESSAGE(e.name() == "test", "section entry name");
  }

  SUBCASE("set integer") {
    e.set(std::int64_t{ std::numeric_limits<std::int64_t>::min() });
    CHECK_MESSAGE(e.get() == "-9223372036854775808", "int64 min text");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == std::numeric_limits<std::int64_t>::min(), "int64 min value");
    e.set(std::int64_t{ std::numeric_limits<std::int64_t>::max() });
    CHECK_MESSAGE(e.get() == "9223372036854775807", "int64 max text");
    e.set(std::uint64_t{ std::numeric_limits<std::uint64_t>::max() });
    CHECK_MESSAGE(e.get() == "18446744073709551615", "uint64 max text");
    e.set(std::int8_t{ -1 });
    CHECK_MESSAGE(e.get() == "-1", "int8 text");
    CHECK_MESSAGE(e.get(std::int8_t{ 0 }) == -1, "int8 value");
    e.set(std::uint8_t{ 255 });
    CHECK_MESSAGE(e.get() == "255", "uint8 text");
    CHECK_MESSAGE(e.get(std::uint8_t{ 0 }) == 255, "uint8 value");
  }

  SUBCASE("set real") {
    const auto double_roundtrip = [&](double value, std::string_view message) {
      e.set(value);
      CHECK_MESSAGE(e.get(0.0) == value, message);
      CHECK_MESSAGE(e.get().find_first_of(".eE") != std::string_view::npos, message);
    };
    const auto float_roundtrip = [&](float value, std::string_view message) {
      e.set(value);
      CHECK_MESSAGE(e.get(0.0f) == value, message);
      CHECK_MESSAGE(e.get().find_first_of(".eE") != std::string_view::npos, message);
    };
    double_roundtrip(1.0, "double 1.0");
    double_roundtrip(0.1, "double 0.1");
    double_roundtrip(-0.1, "double -0.1");
    double_roundtrip(1e-5, "double 1e-5");
    double_roundtrip(1e6, "double 1e6");
    CHECK_MESSAGE(e.get().find_first_of("eE") == std::string_view::npos, "double 1e6 fixed");
    e.set(1e-4);
    CHECK_MESSAGE(e.get().find_first_of("eE") == std::string_view::npos, "double 1e-4 fixed");
    double_roundtrip(1e16, "double 1e16");
    double_roundtrip(std::numeric_limits<double>::max(), "double max");
    double_roundtrip(std::numeric_limits<double>::lowest(), "double lowest");
    e.set(1.0);
    CHECK_MESSAGE(e.get() == "1.0", "double 1.0 text");
    e.set(0.0);
    CHECK_MESSAGE(e.get() == "0.0", "double 0.0 text");
    e.set(-0.0);
    CHECK_MESSAGE(e.get() == "0.0", "double -0.0 text");
    CHECK_MESSAGE(!std::signbit(e.get(0.0)), "double -0.0 sign");
    e.set(1e-5);
    CHECK_MESSAGE(e.get().find_first_of("eE") != std::string_view::npos, "double 1e-5 scientific");
    e.set(1e16);
    CHECK_MESSAGE(e.get().find_first_of("eE") != std::string_view::npos, "double 1e16 scientific");

    e.set(std::numeric_limits<double>::infinity());
    CHECK_MESSAGE(e.get(0.0) == std::numeric_limits<double>::max(), "double inf clamps high");
    e.set(-std::numeric_limits<double>::infinity());
    CHECK_MESSAGE(e.get(0.0) == std::numeric_limits<double>::lowest(), "double inf clamps low");

    e.set(std::numeric_limits<double>::quiet_NaN());
    CHECK_MESSAGE(e.get().empty(), "double NaN clears");
    CHECK_MESSAGE(e.get(7.0) == 7.0, "double NaN fallback one");
    CHECK_MESSAGE(e.get(9.0) == 9.0, "double NaN fallback two");

    float_roundtrip(1.0f, "float 1.0");
    float_roundtrip(0.1f, "float 0.1");
    float_roundtrip(-0.1f, "float -0.1");
    float_roundtrip(1e-5f, "float 1e-5");
    float_roundtrip(1e6f, "float 1e6");
    CHECK_MESSAGE(e.get().find_first_of("eE") == std::string_view::npos, "float 1e6 fixed");
    e.set(1e-4f);
    CHECK_MESSAGE(e.get().find_first_of("eE") == std::string_view::npos, "float 1e-4 fixed");
    float_roundtrip(1e7f, "float 1e7");
    float_roundtrip(std::numeric_limits<float>::max(), "float max");
    float_roundtrip(std::numeric_limits<float>::lowest(), "float lowest");
    e.set(1.0f);
    CHECK_MESSAGE(e.get() == "1.0", "float 1.0 text");
    e.set(0.0f);
    CHECK_MESSAGE(e.get() == "0.0", "float 0.0 text");
    e.set(-0.0f);
    CHECK_MESSAGE(e.get() == "0.0", "float -0.0 text");
    CHECK_MESSAGE(!std::signbit(e.get(0.0f)), "float -0.0 sign");
    e.set(1e-5f);
    CHECK_MESSAGE(e.get().find_first_of("eE") != std::string_view::npos, "float 1e-5 scientific");
    e.set(1e7f);
    CHECK_MESSAGE(e.get().find_first_of("eE") != std::string_view::npos, "float 1e7 scientific");

    e.set(std::numeric_limits<float>::infinity());
    CHECK_MESSAGE(e.get(0.0f) == std::numeric_limits<float>::max(), "float inf clamps high");
    e.set(-std::numeric_limits<float>::infinity());
    CHECK_MESSAGE(e.get(0.0f) == std::numeric_limits<float>::lowest(), "float inf clamps low");

    e.set(std::numeric_limits<float>::quiet_NaN());
    CHECK_MESSAGE(e.get().empty(), "float NaN clears");
    CHECK_MESSAGE(e.get(7.0f) == 7.0f, "float NaN fallback one");
    CHECK_MESSAGE(e.get(9.0f) == 9.0f, "float NaN fallback two");
  }

  SUBCASE("set value rules") {
    e.set("  alpha  "s);
    CHECK_MESSAGE(e.get() == "alpha", "trim string");
    e.set(" beta "s);
    CHECK_MESSAGE(e.get() == "beta", "trim string with spaces");
    e.set("  gamma  "sv);
    CHECK_MESSAGE(e.get() == "gamma", "trim string_view");
    e.set("  delta  ");
    CHECK_MESSAGE(e.get() == "delta", "trim const char");
    e.set(" epsilon\t\f\b\v "s);
    CHECK_MESSAGE(e.get() == "epsilon", "trim whitespace controls");
    e.set("plain"s);
    CHECK_MESSAGE(e.get() == "plain", "plain string");
    e.set("plain view"sv);
    CHECK_MESSAGE(e.get() == "plain view", "plain string_view");
    e.set("  overlap  ");
    e.set(e.get());
    CHECK_MESSAGE(e.get() == "overlap", "overlapping view");
    e.set("keep");
    CHECK_MESSAGE(!e.set("a;b"sv), "reject semicolon");
    CHECK_MESSAGE(!e.set("a#b"), "reject hash");
    CHECK_MESSAGE(!e.set("a\rb"s), "reject carriage return");
    CHECK_MESSAGE(!e.set("a\nb"s), "reject newline");
    CHECK_MESSAGE(!e.set("a\0b"sv), "reject NUL");
    CHECK_MESSAGE(e.get() == "keep", "failed set leaves value unchanged");
  }

  SUBCASE("clear") {
    e.set("value");
    e.clear();
    CHECK_MESSAGE(e.get().empty(), "clear value");
    CHECK_MESSAGE(e.get(7) == 7, "clear integer fallback one");
    CHECK_MESSAGE(e.get(9) == 9, "clear integer fallback two");
    CHECK_MESSAGE(e.get(false) == false, "clear bool fallback one");
    CHECK_MESSAGE(e.get(true) == true, "clear bool fallback two");
    CHECK_MESSAGE(e.get(7.0) == 7.0, "clear double fallback one");
    CHECK_MESSAGE(e.get(9.0) == 9.0, "clear double fallback two");
    CHECK_MESSAGE(e.name() == "test", "clear name");
  }

  SUBCASE("overlap string view") {
    e.set(true);
    const auto view = e.get();
    e.set(view.substr(1));
    CHECK_MESSAGE(e.get() == "rue", "string_view variant overlap");
  }

  SUBCASE("bool word case") {
    for (const auto* w : { "True", "tRuE", "TRUE", "true" }) {
      e.set(w);
      CHECK_MESSAGE(e.get(false), w);
    }
    for (const auto* w : { "False", "fAlSe", "FALSE", "false" }) {
      e.set(w);
      CHECK_MESSAGE(!e.get(true), w);
    }
    for (const auto* w : { "Yes", "yEs", "YES", "yes" }) {
      e.set(w);
      CHECK_MESSAGE(e.get(false), w);
    }
    for (const auto* w : { "No", "nO", "NO", "no" }) {
      e.set(w);
      CHECK_MESSAGE(!e.get(true), w);
    }
    for (const auto* w : { "On", "oN", "ON", "on" }) {
      e.set(w);
      CHECK_MESSAGE(e.get(false), w);
    }
    for (const auto* w : { "Off", "oFf", "OFF", "off" }) {
      e.set(w);
      CHECK_MESSAGE(!e.get(true), w);
    }
  }

  SUBCASE("bool extra") {
    e.set("-0");
    CHECK_MESSAGE(!e.get(true), "bool -0");
    e.set("+0");
    CHECK_MESSAGE(!e.get(true), "bool +0");
    e.set("1.0");
    CHECK_MESSAGE(e.get(false), "bool 1.0");
    e.set("0x1");
    CHECK_MESSAGE(!e.get(false), "0x1 not a number, fallback false");
    CHECK_MESSAGE(e.get(true), "0x1 not a number, fallback true");
  }

  SUBCASE("signed rounding") {
    e.set("0.5");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == 1, "signed round 0.5 half away");
    e.set("-0.5");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == -1, "signed round -0.5 half away");
    e.set("1e-3");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == 0, "signed 1e-3 rounds to 0");
    e.set("1e20");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == std::numeric_limits<std::int64_t>::max(), "signed 1e20 clamps high");
    e.set("-1e20");
    CHECK_MESSAGE(e.get(std::int64_t{ 0 }) == std::numeric_limits<std::int64_t>::min(), "signed -1e20 clamps low");
  }

  SUBCASE("unsigned rounding") {
    e.set("1.5");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == 2, "unsigned round 1.5");
    e.set("0.5");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == 1, "unsigned round 0.5");
    e.set("+1.5");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == 2, "unsigned leading plus, round");
    e.set("1e-3");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == 0, "unsigned 1e-3 rounds to 0");
    e.set("1e20");
    CHECK_MESSAGE(e.get(std::uint64_t{ 0 }) == std::numeric_limits<std::uint64_t>::max(), "unsigned 1e20 clamps high");
    e.set("-+5");
    CHECK_MESSAGE(e.get(std::uint64_t{ 7 }) == 7, "unsigned double sign fallback");
    e.set("--5");
    CHECK_MESSAGE(e.get(std::uint64_t{ 7 }) == 7, "unsigned double minus fallback");
  }

  SUBCASE("sign only") {
    e.set("+");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "plus only float fallback");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "plus only double fallback");
    CHECK_MESSAGE(e.get(std::int64_t{ 7 }) == 7, "plus only signed fallback");
    CHECK_MESSAGE(e.get(std::uint64_t{ 9 }) == 9, "plus only unsigned fallback");
    CHECK_MESSAGE(e.get(true), "plus only bool fallback true");
    CHECK_MESSAGE(!e.get(false), "plus only bool fallback false");

    e.set("-");
    CHECK_MESSAGE(e.get(1.0f) == 1.0f, "minus only float fallback");
    CHECK_MESSAGE(e.get(2.0) == 2.0, "minus only double fallback");
    CHECK_MESSAGE(e.get(std::int64_t{ 7 }) == 7, "minus only signed fallback");
    CHECK_MESSAGE(e.get(std::uint64_t{ 9 }) == 9, "minus only unsigned fallback");
    CHECK_MESSAGE(e.get(true), "minus only bool fallback true");
    CHECK_MESSAGE(!e.get(false), "minus only bool fallback false");
  }

  SUBCASE("real denorm") {
    e.set(std::numeric_limits<float>::denorm_min());
    CHECK_MESSAGE(e.get(0.0f) == std::numeric_limits<float>::denorm_min(), "float denorm roundtrip");
    e.set(std::numeric_limits<double>::denorm_min());
    CHECK_MESSAGE(e.get(0.0) == std::numeric_limits<double>::denorm_min(), "double denorm roundtrip");
    e.set(std::numeric_limits<float>::epsilon());
    CHECK_MESSAGE(e.get(0.0f) == std::numeric_limits<float>::epsilon(), "float epsilon roundtrip");
    e.set(std::numeric_limits<double>::epsilon());
    CHECK_MESSAGE(e.get(0.0) == std::numeric_limits<double>::epsilon(), "double epsilon roundtrip");
  }

  SUBCASE("setter returns") {
    CHECK_MESSAGE(e.set(true), "set bool returns true");
    CHECK_MESSAGE(e.set(1.5f), "set float returns true");
    CHECK_MESSAGE(e.set(1.5), "set double returns true");
    CHECK_MESSAGE(e.set(std::int64_t{ 1 }), "set integer returns true");
    CHECK_MESSAGE(e.set("text"sv), "set string_view returns true");
    CHECK_MESSAGE(e.set("text"s), "set string returns true");
    CHECK_MESSAGE(e.set("text"), "set const char returns true");
    CHECK_MESSAGE(e.set(static_cast<const char*>(nullptr)), "set null clears and returns true");
    CHECK_MESSAGE(e.clear(), "clear returns true");

    e.set("keep");
    const std::string invalid_utf8(1uz, '\xFF');
    CHECK_MESSAGE(!e.set(invalid_utf8), "set string rejects invalid UTF-8");
    CHECK_MESSAGE(!e.set(std::string_view{ invalid_utf8 }), "set string_view rejects invalid UTF-8");
    CHECK_MESSAGE(e.get() == "keep", "invalid UTF-8 set leaves value unchanged");

    CHECK_MESSAGE(!ini::entry{}.set(true), "invalid entry set returns false");
    CHECK_MESSAGE(!ini::entry{}.clear(), "invalid entry clear returns false");
    CHECK_MESSAGE(!ini::section{}.clear(), "invalid section clear returns false");
  }
}

TEST_CASE("invalid handles") {
  ini::entry e;
  CHECK_MESSAGE(!e, "default entry invalid");
  CHECK_MESSAGE(e.name().empty(), "invalid entry name");
  CHECK_MESSAGE(e.get().empty(), "invalid entry text");
  CHECK_MESSAGE(e.get(true), "invalid entry bool fallback true");
  CHECK_MESSAGE(!e.get(false), "invalid entry bool fallback false");
  CHECK_MESSAGE(e.get(1.5f) == 1.5f, "invalid entry float fallback");
  CHECK_MESSAGE(e.get(1.5) == 1.5, "invalid entry double fallback");
  CHECK_MESSAGE(e.get(std::int64_t{ 42 }) == 42, "invalid entry int fallback");

  e.set("x");
  e.set(true);
  e.set(1.0);
  e.set(std::int64_t{ 1 });
  e.clear();
  CHECK_MESSAGE(e.get().empty(), "invalid entry unchanged after set/clear");

  ini::section s;
  CHECK_MESSAGE(!s, "default section invalid");
  CHECK_MESSAGE(s.name().empty(), "invalid section name");
  CHECK_MESSAGE(!s.contains("x"), "invalid section contains");
  CHECK_MESSAGE(!s.find("x"), "invalid section find view");

  auto added = s["x"];
  CHECK_MESSAGE(!added, "invalid section add returns invalid");
  CHECK_MESSAGE(added.name().empty(), "invalid section add name");

  ini::config c;
  const auto& cc = c;
  CHECK_MESSAGE(!cc.find("x"), "missing config find empty");
}

TEST_CASE("invalid state") {
  ini::entry e;
  CHECK_MESSAGE(!e, "invalid entry is falsy");
  CHECK_MESSAGE(e.get().empty(), "invalid entry get empty");
  CHECK_MESSAGE(e.get(42) == 42, "invalid entry get fallback");
  CHECK_MESSAGE(e.get(true) == true, "invalid entry get bool fallback");

  e.set("value");
  CHECK_MESSAGE(e.get().empty(), "invalid entry set does nothing");

  e.clear();
  CHECK_MESSAGE(e.name().empty(), "invalid entry name empty");
  CHECK_MESSAGE(!e.set(true), "invalid entry set bool returns false");
  CHECK_MESSAGE(!e.set(1.5f), "invalid entry set float returns false");
  CHECK_MESSAGE(!e.set(1.5), "invalid entry set double returns false");
  CHECK_MESSAGE(!e.set("x"sv), "invalid entry set view returns false");
  CHECK_MESSAGE(!e.set("x"s), "invalid entry set string returns false");
  CHECK_MESSAGE(!e.set(static_cast<const char*>(nullptr)), "invalid entry set null returns false");

  ini::section s;
  CHECK_MESSAGE(!s, "invalid section is falsy");
  CHECK_MESSAGE(s.name().empty(), "invalid section name empty");
  CHECK_MESSAGE(!s.contains("key"), "invalid section contains false");
  CHECK_MESSAGE(!s.find("key"), "invalid section find empty");
  CHECK_MESSAGE(!s["key"], "invalid section operator[] empty");

  ini::config c;
  CHECK_MESSAGE(static_cast<bool>(c), "constructed config valid");

  ini::config invalid;
  [[maybe_unused]] ini::config owner{ std::move(invalid) };
  CHECK_MESSAGE(!invalid.contains("x"), "invalid config contains false");
  CHECK_MESSAGE(!invalid.find("x"), "invalid config find empty");
  CHECK_MESSAGE(!invalid["x"], "invalid config operator[] empty");

  std::ostringstream os;
  CHECK_MESSAGE(static_cast<bool>(invalid.save(os)), "invalid config save fails");
  CHECK_MESSAGE(os.view().empty(), "invalid config writes nothing");
}

TEST_CASE("empty config") {
  ini::config c;
  CHECK_MESSAGE(static_cast<bool>(c), "empty config valid");

  const auto& cc = c;
  const auto root_view = cc.find("");
  CHECK_MESSAGE(static_cast<bool>(root_view), "empty config root view");
  CHECK_MESSAGE(root_view.name().empty(), "empty config root name");
  CHECK_MESSAGE(!cc.find("missing"), "empty config missing view");

  auto root = c[""];
  CHECK_MESSAGE(static_cast<bool>(root), "empty config root");
  CHECK_MESSAGE(!root.contains("missing"), "empty root contains missing");
  CHECK_MESSAGE(!root.find("missing"), "empty root find missing");

  auto empty = c["empty"];
  CHECK_MESSAGE(static_cast<bool>(empty), "empty section valid");
  CHECK_MESSAGE(empty.name() == "empty", "empty section name");
  CHECK_MESSAGE(c.contains("empty"), "config contains empty section");
  CHECK_MESSAGE(!empty.contains("key"), "empty section contains missing");
  CHECK_MESSAGE(!empty.find("key"), "empty section find missing");
}

TEST_CASE("config") {
  ini::config c;
  auto s = c["Test"];
  auto e = s["Key"];
  CHECK_MESSAGE(static_cast<bool>(c), "config valid");
  CHECK_MESSAGE(static_cast<bool>(s), "config section valid");
  CHECK_MESSAGE(s.name() == "test", "config section stored lowercase");
  CHECK_MESSAGE(c.contains("test"), "config contains case-insensitively");
  CHECK_MESSAGE(c.contains("TEST"), "config contains upper");
  CHECK_MESSAGE(!c.contains(" Test "), "config contains rejects boundaries");
  CHECK_MESSAGE(!c.contains(" [ TEST ] "), "config contains rejects brackets");
  CHECK_MESSAGE(!c.contains("missing"), "config contains missing");
  CHECK_MESSAGE(c["test"].name() == "test", "config lookup reuses section");

  const auto& cc = c;
  const auto fs = cc.find("test");
  CHECK_MESSAGE(static_cast<bool>(fs), "const config find view");
  CHECK_MESSAGE(fs.name() == "test", "config view section name");
  CHECK_MESSAGE(!cc.find("missing"), "missing config find view");

  auto root = c[""];
  CHECK_MESSAGE(static_cast<bool>(root), "config root section");
  CHECK_MESSAGE(root.name().empty(), "config root empty name");
  CHECK_MESSAGE(c.contains(""), "config root contains");
  CHECK_MESSAGE(static_cast<bool>(e), "section entry valid");
  CHECK_MESSAGE(e.name() == "key", "section entry stored lowercase");

  e.set("value");
  CHECK_MESSAGE(s["key"].get() == "value", "section lookup folds");
  CHECK_MESSAGE(s.contains("key"), "section contains case-insensitively");
  CHECK_MESSAGE(s.contains("KEY"), "section contains upper");
  CHECK_MESSAGE(!s.contains(" Key "), "section contains rejects boundaries");
  CHECK_MESSAGE(!s.contains(" [ KEY ] "), "section contains rejects brackets");
  CHECK_MESSAGE(!s.contains("missing"), "section contains missing");

  const auto& cs = s;
  const auto found = cs.find("key");
  CHECK_MESSAGE(static_cast<bool>(found), "const section find view");
  CHECK_MESSAGE(found.get() == "value", "view value");
}

TEST_CASE("view") {
  ini::section_view empty_section;
  CHECK_MESSAGE(!empty_section, "default section view falsy");

  ini::entry_view empty_entry;
  CHECK_MESSAGE(!empty_entry, "default entry view falsy");

  ini::config c;
  c["sec"]["key"].set("value");
  const auto& cc = c;
  const auto section = cc.find("sec");
  CHECK_MESSAGE(static_cast<bool>(section), "section view truthy");
  CHECK_MESSAGE(section.name() == "sec", "section view name");

  const auto entry = section.find("key");
  CHECK_MESSAGE(static_cast<bool>(entry), "entry view truthy");
  CHECK_MESSAGE(entry.get() == "value", "entry view value");
  CHECK_MESSAGE(cc["sec"].name() == "sec", "const config operator[]");
  CHECK_MESSAGE(section["key"].get() == "value", "const section operator[]");
}

TEST_CASE("case insensitive") {
  ini::config c;
  auto s = c["MixedCase"];
  CHECK_MESSAGE(static_cast<bool>(s), "mixed case section");
  CHECK_MESSAGE(c.contains("mixedcase"), "case-insensitive contains");
  CHECK_MESSAGE(c.contains("MIXEDCASE"), "case-insensitive contains upper");
  CHECK_MESSAGE(!c.contains(" [ mixedCASE ] "), "bracket section name rejected");

  auto e = s["KeyName"];
  e.set("v");

  const auto lower = s.find("keyname");
  CHECK_MESSAGE((lower && lower.get() == "v"), "entry lookup case-insensitive");

  const auto upper = s.find("KEYNAME");
  CHECK_MESSAGE((upper && upper.get() == "v"), "entry lookup upper");
  CHECK_MESSAGE(!s.find(" [ keyname ] "), "bracket entry name rejected");
  CHECK_MESSAGE(c["MixedCase"].name() == "mixedcase", "section stored lowercase");
  CHECK_MESSAGE(s["KeyName"].name() == "keyname", "entry stored lowercase");
}

TEST_CASE("ordering") {
  ini::config c;
  c["alpha"]["one"].set("1");
  c["alpha"]["two"].set("2");
  c["beta"]["three"].set("3");
  c["alpha"]["four"].set("4");
  c["alpha"]["one"].set("updated");
  CHECK_MESSAGE(c["alpha"]["one"].get() == "updated", "order update one");
  CHECK_MESSAGE(c["alpha"]["two"].get() == "2", "order two intact");
  CHECK_MESSAGE(c["alpha"]["four"].get() == "4", "order four intact");
  CHECK_MESSAGE(c["beta"]["three"].get() == "3", "order beta intact");
}

TEST_CASE("root section") {
  ini::config c;
  auto root = c[""];
  CHECK_MESSAGE(static_cast<bool>(root), "root exists via operator[]");
  CHECK_MESSAGE(c.contains(""), "root exists via contains");
  CHECK_MESSAGE(static_cast<bool>(c.find("")), "root exists via find");
  CHECK_MESSAGE(!c.find("   "), "whitespace-only lookup is invalid");

  root["key"].set("value");
  CHECK_MESSAGE(root["key"].get() == "value", "root entry get");
  CHECK_MESSAGE(c[""]["key"].get() == "value", "root entry via operator[]");
  CHECK_MESSAGE(!c["   "], "whitespace-only section is invalid");
}

TEST_CASE("name rules") {
  ini::config c;
  auto s = c["SEC"];
  CHECK_MESSAGE(s.name() == "sec", "config name stored lowercase");

  auto e = s["KEY"];
  CHECK_MESSAGE(e.name() == "key", "entry name stored lowercase");
  CHECK_MESSAGE(s["key"].name() == "key", "entry lookup lowercase");
  CHECK_MESSAGE(c["sec"].name() == "sec", "config lookup lowercase");
  CHECK_MESSAGE(!c[" SEC "], "leading whitespace rejected");
  CHECK_MESSAGE(!c["SEC "], "trailing whitespace rejected");

  auto spaced_section = c["S EC"];
  CHECK_MESSAGE(spaced_section.name() == "s ec", "interior whitespace stored lowercase");
  CHECK_MESSAGE(!c["S#C"], "hash in section name rejected");
  CHECK_MESSAGE(!c["S;C"], "semicolon in section name rejected");

  CHECK_MESSAGE(!c["S\0C"sv], "NUL in section name rejected");
  CHECK_MESSAGE(!c["A[B]"], "brackets in section name rejected");

  auto equal_section = c["a=b"];
  CHECK_MESSAGE(equal_section.name() == "a=b", "equal section name allowed");
  CHECK_MESSAGE(!c["SEC"][""], "empty entry name rejected");
  CHECK_MESSAGE(!c["SEC"]["a=b"], "equal entry name rejected");
  CHECK_MESSAGE(!c["SEC"][" K"], "leading entry whitespace rejected");
  CHECK_MESSAGE(!c["SEC"]["K "], "trailing entry whitespace rejected");
  CHECK_MESSAGE(!c["SEC"]["K#Y"], "hash in entry name rejected");
  CHECK_MESSAGE(!c["SEC"]["K;Y"], "semicolon in entry name rejected");

  CHECK_MESSAGE(!c["SEC"]["K\0Y"sv], "NUL in entry name rejected");
  CHECK_MESSAGE(!c["SEC"]["[K]"], "leading bracket entry name rejected");

  auto bracket_entry = c["SEC"]["K[E]Y"];
  CHECK_MESSAGE(bracket_entry.name() == "k[e]y", "interior brackets stored lowercase");

  bracket_entry.set("value");
  CHECK_MESSAGE(c["SEC"]["k[e]y"].get() == "value", "bracket entry lookup folds case");

  const std::string invalid_utf8(1uz, '\xFF');
  CHECK_MESSAGE(!c[invalid_utf8], "invalid UTF-8 section name rejected");
  CHECK_MESSAGE(!c["SEC"][invalid_utf8], "invalid UTF-8 entry name rejected");
}

TEST_CASE("error codes") {
  static_assert(std::is_error_code_enum_v<ini::errc>);
  const std::error_code ec = ini::errc::internal;
  CHECK_MESSAGE(ini::category().name() == "ini"sv, "ini category name");
  CHECK_MESSAGE(ec.category() == ini::category(), "ini error category");
  CHECK_MESSAGE(ec.message() == "Unexpected exception", "ini error message");
  CHECK_MESSAGE(ec == ini::make_error_code(ini::errc::internal), "ini make_error_code");
  CHECK_MESSAGE(ini::make_error_code(ini::errc::invalid_encoding).message() == "Invalid encoding",
    "ini encoding error message");
  CHECK_MESSAGE((std::error_code{ 123, ini::category() }.message() == "Unknown error"), "unknown error message");
}

TEST_CASE("remove") {
  SUBCASE("config clear") {
    ini::config c;
    c["s"]["k"].set("v");
    c.clear();
    CHECK_MESSAGE(static_cast<bool>(c), "clear leaves valid config");
    CHECK_MESSAGE(!c.contains("s"), "clear removes sections");
    CHECK_MESSAGE(c.find("").name().empty(), "clear leaves empty root");
  }

  SUBCASE("entries and sections") {
    ini::config c;
    auto a = c["a"];
    a["one"].set("1");
    a["two"].set("2");
    a["three"].set("3");
    a["gpu[0]"].set("gpu");
    CHECK_MESSAGE(a.remove("two"), "remove middle entry");
    CHECK_MESSAGE(!a.contains("two"), "middle entry gone");
    CHECK_MESSAGE((a["one"].get() == "1" && a["three"].get() == "3"), "entries around middle survive");
    CHECK_MESSAGE(a.remove("one"), "remove first entry");
    CHECK_MESSAGE((a["three"].get() == "3" && a["gpu[0]"].get() == "gpu"), "entries after first survive");
    CHECK_MESSAGE(a.remove("gpu[0]"), "remove bracket entry");
    CHECK_MESSAGE((!a.contains("gpu[0]") && a["three"].get() == "3"), "bracket entry gone");
    CHECK_MESSAGE(a.remove("three"), "remove last entry");
    CHECK_MESSAGE(!a.contains("three"), "last entry gone");
    CHECK_MESSAGE(a.remove("missing"), "missing entry removal succeeds");

    a["new"].set("new");
    CHECK_MESSAGE(a["new"].get() == "new", "entry can be re-added after removal");
    CHECK_MESSAGE(a.clear(), "section clear succeeds");
    CHECK_MESSAGE((!a.contains("new") && a.name() == "a"), "section clear leaves section name");

    c["b"]["x"].set("x");
    c["d"]["y"].set("y");
    c["a=b"]["z"].set("z");
    CHECK_MESSAGE(c.remove("b"), "remove middle section");
    CHECK_MESSAGE(!c.contains("b"), "middle section gone");
    CHECK_MESSAGE((c["a"].contains("new") == false && c["d"].find("y").get() == "y"), "later section survives");
    CHECK_MESSAGE(c["a=b"].find("z").get() == "z", "equal-named section survives");
    CHECK_MESSAGE(c.remove("a=b"), "remove equal-named section");
    CHECK_MESSAGE(!c.contains("a=b"), "equal-named section gone");
    CHECK_MESSAGE(c.remove("missing"), "missing section removal succeeds");

    c["new-section"]["k"].set("v");
    CHECK_MESSAGE(c["new-section"].find("k").get() == "v", "section can be re-added after removal");

    c[""]["root"].set("r");
    CHECK_MESSAGE(c.remove(""), "root removal succeeds");
    CHECK_MESSAGE(!c.find("").contains("root"), "root entries removed");

    c[""]["root"].set("r");
    CHECK_MESSAGE(c.remove("   "), "whitespace removal succeeds");
    CHECK_MESSAGE(c.find("").contains("root"), "whitespace does not target root");
    CHECK_MESSAGE((c["a"].name() == "a" && c["d"].contains("y")), "sections survive root removal");

    CHECK_MESSAGE(!ini::section{}.remove("x"), "invalid section remove returns false");

    ini::config moved_from;
    ini::config moved{ std::move(moved_from) };
    CHECK_MESSAGE(!moved_from.remove("x"), "invalid config remove returns false");
  }
}

TEST_CASE("move") {
  ini::config c;
  ini::config moved{ std::move(c) };
  CHECK_MESSAGE(static_cast<bool>(moved), "moved config valid");
  CHECK_MESSAGE(!c, "moved-from config invalid");

  ini::config assigned;
  assigned = std::move(moved);
  CHECK_MESSAGE(static_cast<bool>(assigned), "move-assigned config valid");
  CHECK_MESSAGE(!moved, "move-assigned-from config invalid");
}

TEST_CASE("value equals") {
  SUBCASE("save") {
    ini::config c;
    c["sec"]["a"].set("b=c");
    CHECK_MESSAGE(c["sec"]["a"].get() == "b=c", "config value with equals");

    std::ostringstream os;
    const text expected_text{
      "[sec]",
      "a = b=c",
    };
    CHECK_MESSAGE(!c.save(os, compact_format), "save value with equals");
    CHECK_MESSAGE(os.view() == expected_text, "saved value with equals");
  }
  SUBCASE("load") {
    ini::config c;
    const text input_text{
      "[sec]",
      "a=b=c",
    };
    std::istringstream is{ input_text.str() };
    CHECK_MESSAGE(!c.load(is), "load value with equals");
    CHECK_MESSAGE(c["sec"]["a"].get() == "b=c", "loaded value with equals");
    CHECK_MESSAGE(c["sec"]["a"].name() == "a", "only first equals splits name");
  }
}

TEST_CASE("write") {
  ini::config empty;
  std::ostringstream empty_os;
  CHECK_MESSAGE(!empty.save(empty_os, compact_format), "save returns success");
  CHECK_MESSAGE(empty_os.view().empty(), "empty config writes nothing");

  ini::config c;
  c[""]["root"].set("r");
  auto section = c["sec"];
  section["key"].set("value");
  c["empty"];

  std::ostringstream os;
  const text expected_text{
    "root = r",
    "",
    "[sec]",
    "key = value",
    "",
    "[empty]",
  };
  c.save(os, compact_format);
  CHECK_MESSAGE(os.view() == expected_text, "write layout");

  std::ostringstream streamed_os;
  streamed_os << c;
  std::ostringstream default_os;
  c.save(default_os, ini::config::format{});
  CHECK_MESSAGE(streamed_os.view() == default_os.view(), "operator<< uses default format");

  ini::config first;
  first["sec"];
  std::ostringstream first_os;
  first.save(first_os, compact_format);
  CHECK_MESSAGE(first_os.view() == text{ "[sec]" }, "first section has no leading blank");

  ini::config empty_value;
  empty_value[""]["empty"].set("");
  std::ostringstream empty_value_os;
  empty_value.save(empty_value_os, compact_format);
  CHECK_MESSAGE(empty_value_os.view() == text{ "empty =" }, "empty value written");
}

TEST_CASE("write alignment") {
  const file alignment_file{
    "alignment.ini",
    "[short] ; section",
    "a = 1 ; one",
    "longer = 22",
    "x = 3 ; three",
    "",
    "# entry description",
    "z = 4 ; four",
    "[longer-section] ; long",
  };
  const text alignment_text{
    "[short]      ; section",
    "a = 1        ; one",
    "longer = 22",
    "x = 3        ; three",
    "",
    "# entry description",
    "z = 4  ; four",
    "",
    "[longer-section]  ; long",
  };
  const text alignment_compact_text{
    "[short]",
    "a = 1",
    "longer = 22",
    "x = 3",
    "z = 4",
    "",
    "[longer-section]",
  };

  ini::config c;
  CHECK_MESSAGE(!c.load(alignment_file.path()), "alignment fixture loads");

  std::ostringstream alignment_os;
  c.save(alignment_os, comments_format);
  CHECK_MESSAGE(alignment_os.view() == alignment_text, "inline alignment per block");

  std::ostringstream alignment_compact_os;
  c.save(alignment_compact_os, compact_format);
  CHECK_MESSAGE(alignment_compact_os.view() == alignment_compact_text, "descriptions omitted without comments");
}

TEST_CASE("long line alignment") {
  const std::string long_value(81, 'x');
  const file fixture_file{
    "long-alignment.ini",
    "[s]",
    "short = 1 ; short comment",
    "long = " + long_value + " ; long comment",
  };
  const text expected_text{
    "[s]",
    "short = 1  ; short comment",
    "long = " + long_value + "  ; long comment",
  };

  ini::config c;
  CHECK_MESSAGE(!c.load(fixture_file.path()), "long alignment fixture loads");

  std::ostringstream os;
  c.save(os, comments_format);
  CHECK_MESSAGE(os.view() == expected_text, "over-limit lines do not widen alignment");
}

TEST_CASE("entry section spacing") {
  const file fixture_file{
    "entry-section-spacing.ini",
    "[video]",
    "[audio]",
    "[long section name 1]",
    "k=v",
  };
  const text expected_text{
    "[video]",
    "[audio]",
    "",
    "[long section name 1]",
    "k = v",
  };

  ini::config c;
  CHECK_MESSAGE(!c.load(fixture_file.path()), "entry section fixture loads");

  std::ostringstream os;
  c.save(os, compact_format);
  CHECK_MESSAGE(os.view() == expected_text, "sections with entries are separated");

  std::ostringstream commented_os;
  c.save(commented_os, comments_format);
  CHECK_MESSAGE(commented_os.view() == expected_text, "entry section spacing ignores comments");

  const file first_file{
    "entry-section-first.ini",
    "[long section name 1]",
    "k=v",
  };
  const text first_text{
    "[long section name 1]",
    "k = v",
  };

  ini::config first;
  CHECK_MESSAGE(!first.load(first_file.path()), "first entry section fixture loads");

  std::ostringstream first_os;
  first.save(first_os, compact_format);
  CHECK_MESSAGE(first_os.view() == first_text, "first section has no leading blank");
}

TEST_CASE("section comment alignment") {
  const file fixture_file{
    "section-comment-alignment.ini",
    "[video] ; one",
    "[audio longer] ; two",
    "[long section name 1] ; three",
    "k=v",
  };
  const text expected_text{
    "[video]         ; one",
    "[audio longer]  ; two",
    "",
    "[long section name 1]  ; three",
    "k = v",
  };

  ini::config c;
  CHECK_MESSAGE(!c.load(fixture_file.path()), "section comment fixture loads");

  std::ostringstream os;
  c.save(os, comments_format);
  CHECK_MESSAGE(os.view() == expected_text, "sections align, entry sections start a new block");
}

TEST_CASE("write cross alignment") {
  const file shared_file{
    "alignment-shared.ini",
    "[long section name] ; section comment",
    "k=v ; entry comment",
  };
  const text shared_text{
    "[long section name]  ; section comment",
    "k = v                ; entry comment",
  };

  ini::config shared;
  CHECK_MESSAGE(!shared.load(shared_file.path()), "shared block fixture loads");

  std::ostringstream shared_os;
  shared.save(shared_os, comments_format);
  CHECK_MESSAGE(shared_os.view() == shared_text, "sections and entries share alignment");

  const file reset_file{
    "alignment-reset.ini",
    "[long section name] ; section comment",
    "; resets comment alignment",
    "k=v ; entry comment",
  };
  const text reset_text{
    "[long section name]  ; section comment",
    "",
    "# resets comment alignment",
    "k = v  ; entry comment",
  };

  ini::config reset;
  CHECK_MESSAGE(!reset.load(reset_file.path()), "reset block fixture loads");

  std::ostringstream reset_os;
  reset.save(reset_os, comments_format);
  CHECK_MESSAGE(reset_os.view() == reset_text, "description resets alignment");
}

TEST_CASE("format options") {
  ini::config c;
  c[""]["key"].set("v");

  std::ostringstream os;
  c.save(os, { .bom = true, .crlf = true, .comments = false });
  CHECK_MESSAGE(os.view() == "\xEF\xBB\xBFkey = v\r\n", "write BOM and CRLF");

  ini::config empty;
  std::ostringstream empty_os;
  empty.save(empty_os, { .bom = true, .crlf = true });
  CHECK_MESSAGE(empty_os.view() == "\xEF\xBB\xBF", "empty write emits BOM only");

  const file fixture_file{ "format.ini" };
  CHECK_MESSAGE(!c.save(fixture_file.path(), { .bom = true, .crlf = true, .comments = false }), "save format");
  CHECK_MESSAGE(fixture_file.read() == "\xEF\xBB\xBFkey = v\r\n", "save BOM and CRLF");

  const file default_file{ "format-default.ini" };
  CHECK_MESSAGE(!c.save(default_file.path()), "default save format");
#ifdef _WIN32
  CHECK_MESSAGE(default_file.read() == "\xEF\xBB\xBFkey = v\r\n", "Windows save defaults");
#else
  CHECK_MESSAGE(default_file.read() == "key = v\n", "POSIX save defaults");
#endif
}

TEST_CASE("write descriptions") {
  SUBCASE("descriptions") {
    const file fixture_file{
      "write-descriptions.ini",
      "# first section",
      "[a]",
      "# entry one",
      "one = 1 ; one",
      "two = 2",
      "# last entry",
      "three = 3",
      "[four]",
      "five = 5",
    };
    const text expected_text{
      "# first section",
      "[a]",
      "",
      "# entry one",
      "one = 1  ; one",
      "",
      "two = 2",
      "",
      "# last entry",
      "three = 3",
      "",
      "[four]",
      "five = 5",
    };
    const text compact_text{
      "[a]",
      "one = 1",
      "two = 2",
      "three = 3",
      "",
      "[four]",
      "five = 5",
    };

    ini::config c;
    CHECK_MESSAGE(!c.load(fixture_file.path()), "description fixture loads");

    std::ostringstream os;
    c.save(os, comments_format);
    CHECK_MESSAGE(os.view() == expected_text, "description blank lines");

    std::ostringstream compact_os;
    c.save(compact_os, compact_format);
    CHECK_MESSAGE(compact_os.view() == compact_text, "description blank lines omitted with comments");

    const file last_file{
      "write-last-description.ini",
      "[z]",
      "# last",
      "x = 1",
    };

    ini::config last;
    CHECK_MESSAGE(!last.load(last_file.path()), "last description fixture loads");

    const text last_text{
      "[z]",
      "",
      "# last",
      "x = 1",
    };

    std::ostringstream last_os;
    last.save(last_os, comments_format);
    CHECK_MESSAGE(last_os.view() == last_text, "no trailing blank after description entry");
  }

  SUBCASE("empty descriptions") {
    const file fixture_file{
      "empty-descriptions.ini",
      "#",
      "first = false ;",
      "",
      "# kept",
      "first = true ; An empty in-line comment is removed.",
    };

    ini::config c;
    CHECK_MESSAGE(!c.load(fixture_file.path()), "empty description fixture loads");

    const text expected_text{
      "# kept",
      "first = true  ; An empty in-line comment is removed.",
    };

    std::ostringstream os;
    c.save(os, comments_format);
    CHECK_MESSAGE(os.view() == expected_text, "all-empty description is removed");
  }
}

TEST_CASE("unicode width") {
  const file fixture_file{
    "unicode-width.ini",
    "[s] ; section",
    "k = 😀 ; entry",
  };
  const text expected_text{
    "[s]     ; section",
    "k = 😀  ; entry",
  };

  ini::config c;
  CHECK_MESSAGE(!c.load(fixture_file.path()), "unicode width fixture loads");

  std::ostringstream os;
  c.save(os, comments_format);
  CHECK_MESSAGE(os.view() == expected_text, "emoji width is two columns");

  const file cjk_file{
    "unicode-cjk.ini",
    "[s] ; section",
    "k = 统一码 ; entry",
  };
  const text cjk_text{
    "[s]         ; section",
    "k = 统一码  ; entry",
  };

  ini::config cjk;
  CHECK_MESSAGE(!cjk.load(cjk_file.path()), "CJK width fixture loads");

  std::ostringstream cjk_os;
  cjk.save(cjk_os, comments_format);
  CHECK_MESSAGE(cjk_os.view() == cjk_text, "CJK width is two columns");

  const file combining_file{
    "unicode-combining.ini",
    "[s] ; section",
    "k = 3́3 ; entry",
  };
  const text combining_text{
    "[s]     ; section",
    "k = 3́3  ; entry",
  };

  ini::config combining;
  CHECK_MESSAGE(!combining.load(combining_file.path()), "combining width fixture loads");

  std::ostringstream combining_os;
  combining.save(combining_os, comments_format);
  CHECK_MESSAGE(combining_os.view() == combining_text, "combining mark is zero width");
}

TEST_CASE("fuzz round trip") {
  std::mt19937 rng{ 0xC0FFEE };  // NOLINT(bugprone-random-generator-seed)
  const auto pick = [&](std::size_t count) {
    return rng() % count;
  };

  const std::string_view sections[]{
    "alpha",
    "beta",
    "a=b",
    "Mixed",
    "empty",
  };
  const std::string_view keys[]{
    "key",
    "KeyName",
    "gpu[0]",
    "a b",
    "long-key",
  };
  const std::string_view values[]{
    "one",
    "two",
    "one=two",
    "π",
    "value with space",
    "=leading",
    "",
  };

  for (int i = 0; i < 128; ++i) {
    std::string input_text;
    const auto section_count = 1 + pick(5);
    for (std::size_t s = 0; s < section_count; ++s) {
      if (pick(3) == 0) {
        input_text += "# section description\n";
      }
      input_text += '[';
      input_text += sections[pick(std::size(sections))];
      input_text += ']';
      if (pick(3) == 0) {
        input_text += " ; section comment";
      }
      input_text += '\n';
      const auto entry_count = pick(7);
      for (std::size_t e = 0; e < entry_count; ++e) {
        if (pick(4) == 0) {
          input_text += "# entry description\n";
        }
        input_text += keys[pick(std::size(keys))];
        input_text += " = ";
        input_text += values[pick(std::size(values))];
        if (pick(4) == 0) {
          input_text += " ; entry comment";
        }
        input_text += '\n';
      }
      input_text += '\n';
    }

    const file fixture_file{
      "fuzz.ini",
      input_text,
    };

    ini::config first;
    CHECK_MESSAGE(!first.load(fixture_file.path()), "fuzz fixture loads");

    std::ostringstream first_os;
    first.save(first_os, comments_format);

    const file saved_file{
      "fuzz.ini",
      first_os.view(),
    };

    ini::config second;
    CHECK_MESSAGE(!second.load(saved_file.path()), "fuzz output reloads");

    std::ostringstream second_os;
    second.save(second_os, comments_format);
    CHECK_MESSAGE(first_os.view() == second_os.view(), "fuzz round trip is stable");
  }
}

TEST_CASE("stream") {
  SUBCASE("stream load") {
    ini::config c;
    c[""]["keep"].set("value");

    std::istringstream too_large_is{ "abc" };
    CHECK_MESSAGE(c.load(too_large_is, 2) == std::make_error_code(std::errc::value_too_large), "stream limit fails");
    CHECK_MESSAGE(c[""]["keep"].get() == "value", "limited load keeps state");

    std::istringstream bad_is;
    bad_is.setstate(std::ios::failbit);
    CHECK_MESSAGE(c.load(bad_is) == std::make_error_code(std::errc::io_error), "failed load stream");

    std::ostringstream failed_os;
    failed_os.setstate(std::ios::failbit);
    CHECK_MESSAGE(c.save(failed_os) == std::make_error_code(std::errc::io_error), "failed save stream");
  }

  SUBCASE("stream errors") {
    ini::config c;

    const text source_text{
      "# root desc",
      "root = r",
      "[sec]",
      "key = value",
    };

    std::istringstream source_is{ source_text.str() };
    CHECK_MESSAGE(!c.load(source_is), "stream load succeeds");
    CHECK_MESSAGE(c[""]["root"].get() == "r", "stream root entry");
    CHECK_MESSAGE(c["sec"]["key"].get() == "value", "stream section entry");

    std::istringstream limited_is{ text{ "root = r" }.str() };
    CHECK_MESSAGE(!c.load(limited_is, 9), "limited stream load succeeds");
    CHECK_MESSAGE(c[""]["root"].get() == "r", "limited stream root entry");

    c["old"]["key"].set("value");

    const text oversized_text{
      "root = r",
      "ignored = no",
    };

    std::istringstream oversized_is{ oversized_text.str() };
    CHECK_MESSAGE(c.load(oversized_is, 9) == std::make_error_code(std::errc::value_too_large),
      "oversized stream fails");
    CHECK_MESSAGE(c["old"]["key"].get() == "value", "oversized load keeps state");

    std::istringstream empty_is;
    CHECK_MESSAGE(!c.load(empty_is, 0), "zero limit empty stream succeeds");
    CHECK_MESSAGE(!c.contains("old"), "empty stream replaces state");
  }
}

TEST_CASE("load") {
  const file fixture_file{
    "load.ini",
    "\xEF\xBB\xBFroot = r",
    "[ A ] ; c",
    "x = 1 ; xc",
    "[a] ; c",
    "y = 2",
  };

  ini::config c;
  auto ec = c.load(fixture_file.path());
  CHECK_MESSAGE(!ec, "load succeeds");
  CHECK_MESSAGE(c.contains("a"), "loaded section");

  auto section = c.find("a");
  CHECK_MESSAGE(section.name() == "a", "loaded section stored lowercase");
  CHECK_MESSAGE((section.find("x") && section.find("x").get() == "1"), "loaded entry");
  CHECK_MESSAGE((section.find("y") && section.find("y").get() == "2"), "merged entry");

  auto root = c.find("");
  CHECK_MESSAGE((root.find("root") && root.find("root").get() == "r"), "loaded root entry");

  std::ostringstream os;
  c.save(os, comments_format);
  CHECK_MESSAGE(os.view().contains("[a]    ; c"), "section comment written");
  CHECK_MESSAGE(os.view().contains("x = 1  ; xc"), "entry comment written");

  std::ostringstream compact_os;
  c.save(compact_os, compact_format);
  CHECK_MESSAGE(compact_os.view().contains("[a]"), "named section written");
  CHECK_MESSAGE(!compact_os.view().contains(';'), "compact omits comments");
  CHECK_MESSAGE(!compact_os.view().contains("[]"), "compact omits anonymous sections");

  const file invalid_file{
    "load-invalid.ini",
    "root = r",
    "# should drop with invalid section",
    "[broken",
    "ignored = 1",
    "# should drop inside broken",
    "[good] ; c",
    "key = value",
    "bad[name] = nope",
    "ignored2 = 2",
    "[ok]",
    "key2 = value2",
    "[trailing] junk",
    "ignored3 = 3",
    "[emptykey]",
    "# should drop with invalid entry",
    "= nope",
    "ignored4 = 4",
    "[commentbefore]",
    "key ; x = value",
    "ignored5 = 5",
    "[blank]",
    "# should drop before blank",
    "",
    "ignored6 = 6",
    "[after]",
    "ok = yes",
    "[repeat] ; c",
    "r1 = 1",
    "[broken2",
    "r2 = 2",
    "[repeat] ; c",
    "r3 = 3",
    "[dup] ; c",
    "k = first",
    "k = second",
  };

  const file utf8_file{
    "load-utf8.ini",
    "[bad\xFF]",
    "ignored = 1",
    "[good]",
    "bad = \xFF",
    "\xFF = nope",
    "ok = yes",
    "# bad \xFF",
    "after = no",
  };

  ini::config invalid;
  CHECK_MESSAGE(!invalid.load(invalid_file.path()), "invalid load succeeds");

  auto invalid_root = invalid.find("");
  CHECK_MESSAGE((invalid_root.find("root") && invalid_root.find("root").get() == "r"), "root before invalid section");

  auto good = invalid.find("good");
  CHECK_MESSAGE((good.find("key") && good.find("key").get() == "value"), "entry before invalid entry");
  CHECK_MESSAGE((good.find("bad[name]") && good.find("bad[name]").get() == "nope"), "bracket entry loaded");
  CHECK_MESSAGE((good.find("ignored2") && good.find("ignored2").get() == "2"), "entry after bracket entry loaded");

  auto ok = invalid.find("ok");
  CHECK_MESSAGE((ok.find("key2") && ok.find("key2").get() == "value2"), "entry after invalid section");
  CHECK_MESSAGE(!invalid.find("trailing"), "trailing section header rejected");

  auto emptykey = invalid.find("emptykey");
  CHECK_MESSAGE((emptykey && emptykey.find("ignored4") && emptykey.find("ignored4").get() == "4"),
    "empty entries drop only line");

  auto commentbefore = invalid.find("commentbefore");
  CHECK_MESSAGE((commentbefore && commentbefore.find("ignored5") && commentbefore.find("ignored5").get() == "5"),
    "comment before equals drops only line");

  auto after = invalid.find("after");
  CHECK_MESSAGE((after.find("ok") && after.find("ok").get() == "yes"), "entry after empty name");

  auto repeat = invalid.find("repeat");
  CHECK_MESSAGE((repeat.find("r1") && repeat.find("r1").get() == "1"), "repeat section survives invalid");
  CHECK_MESSAGE((repeat.find("r3") && repeat.find("r3").get() == "3"), "repeat section merges after invalid");

  auto duplicate = invalid.find("dup");
  CHECK_MESSAGE((duplicate.find("k") && duplicate.find("k").get() == "second"), "duplicate key last wins");

  std::ostringstream invalid_os;
  invalid.save(invalid_os, comments_format);
  CHECK_MESSAGE(!invalid_os.view().contains("should drop with invalid section"),
    "invalid section drops preceding comments");
  CHECK_MESSAGE(invalid_os.view().contains("should drop inside broken"),
    "comments after invalid section reach the next section");
  CHECK_MESSAGE(!invalid_os.view().contains("should drop before blank"), "blank line drops pending comments");
  CHECK_MESSAGE(!invalid_os.view().contains("should drop with invalid entry"),
    "invalid entry drops preceding comments");

  ini::config utf8;
  CHECK_MESSAGE(!utf8.load(utf8_file.path()), "invalid UTF-8 load succeeds");
  CHECK_MESSAGE(!utf8.contains("bad"), "invalid UTF-8 section skipped");

  auto utf8_good = utf8.find("good");
  const std::string invalid_name(1uz, '\xFF');
  CHECK_MESSAGE(!utf8_good.find(invalid_name), "invalid UTF-8 entry name dropped");
  CHECK_MESSAGE(!utf8_good.find("bad"), "invalid UTF-8 value dropped");
  CHECK_MESSAGE((utf8_good.find("ok") && utf8_good.find("ok").get() == "yes"), "invalid UTF-8 entry dropped");
  CHECK_MESSAGE((utf8_good.find("after") && utf8_good.find("after").get() == "no"), "invalid UTF-8 comment dropped");

  ini::config old;
  old["s"]["k"].set("v");
  const auto missing_path = directory / "load-missing.ini";

  std::filesystem::remove(missing_path, ec);
  REQUIRE(!std::filesystem::exists(missing_path));

  const auto missing = old.load(missing_path);
  CHECK_MESSAGE(static_cast<bool>(missing), "missing load fails");
  CHECK_MESSAGE(old["s"]["k"].get() == "v", "failed load keeps state");
  CHECK_MESSAGE(static_cast<bool>(old.load(directory)), "directory load fails");

  const auto reject_bom = [](std::string_view name, std::string_view content, std::string_view message) {
    const file fixture_file{ name, content };
    ini::config bom;
    bom["s"]["k"].set("v");
    const auto ec = bom.load(fixture_file.path());
    CHECK_MESSAGE(ec == ini::make_error_code(ini::errc::invalid_encoding), message);
    CHECK_MESSAGE(bom["s"]["k"].get() == "v", message);
  };

  const file empty_file{
    "load-empty.ini",
    "",
  };

  ini::config empty_config;
  empty_config["s"]["k"].set("v");
  CHECK_MESSAGE(!empty_config.load(empty_file.path()), "empty load succeeds");
  CHECK_MESSAGE(!empty_config.contains("s"), "empty load replaces state");

  reject_bom("load-bom16.ini", "\xFF\xFEx = y", "UTF-16 BOM rejected");
  reject_bom("load-bom32.ini", "\x00\x00\xFE\xFFx = y"sv, "UTF-32 BOM rejected");

  const file crlf_file{
    "load-crlf.ini",
    "# root desc\r",
    "root = r\r",
    "[sec]\r",
    "key = v",
  };

  ini::config crlf;
  CHECK_MESSAGE(!crlf.load(crlf_file.path()), "CRLF load succeeds");

  auto crlf_root = crlf.find("");
  CHECK_MESSAGE((crlf_root.find("root") && crlf_root.find("root").get() == "r"), "CRLF root entry");

  auto crlf_section = crlf.find("sec");
  CHECK_MESSAGE((crlf_section.find("key") && crlf_section.find("key").get() == "v"), "CRLF entry");

  const text crlf_text{
    "# root desc",
    "root = r",
    "",
    "[sec]",
    "key = v",
  };

  std::ostringstream crlf_os;
  crlf.save(crlf_os, comments_format);
  CHECK_MESSAGE(crlf_os.view() == crlf_text, "CRLF comments round trip");

  const file nul_file{
    "load-nul.ini",
    "root = a\0ignored = b"sv,
  };

  ini::config nul;
  CHECK_MESSAGE(!nul.load(nul_file.path()), "NUL load succeeds");
  CHECK_MESSAGE(!nul[""].contains("root"), "NUL invalidates line");
  CHECK_MESSAGE(!nul[""].contains("ignored"), "NUL content ignored");

  const file nul_resume_file{
    "load-nul-resume.ini",
    "root = a\0"sv,
    "resumed = b",
  };

  ini::config nul_resume;
  CHECK_MESSAGE(!nul_resume.load(nul_resume_file.path()), "NUL resume load succeeds");
  CHECK_MESSAGE(!nul_resume[""].contains("root"), "NUL invalidates line");
  CHECK_MESSAGE(nul_resume[""].contains("resumed"), "NUL content resumed");
}

TEST_CASE("nul") {
  const file fixture_file{
    "load-nul-parts.ini",
    "# bad \0"sv,
    "[bad\0]"sv,
    "[good] ; \0"sv,
    "bad\0 = nope"sv,
    "value = \0"sv,
    "kept = yes ; \0"sv,
  };

  ini::config c;
  CHECK_MESSAGE(!c.load(fixture_file.path()), "NUL parts fixture loads");
  CHECK_MESSAGE(!c.find("bad"), "NUL in section name drops section");

  auto good = c.find("good");
  CHECK_MESSAGE(!good.find("bad\0"sv), "NUL in entry name drops entry");
  CHECK_MESSAGE(!good.find("value"), "NUL in value drops entry");
  CHECK_MESSAGE((good.find("kept") && good.find("kept").get() == "yes"), "NUL in inline comment keeps entry");

  std::ostringstream os;
  c.save(os, comments_format);
  CHECK_MESSAGE(os.view().contains("[good]"), "NUL in section inline comment keeps section");
  CHECK_MESSAGE(!os.view().contains(';'), "NUL in inline comments dropped");
  CHECK_MESSAGE(!os.view().contains("bad"), "NUL in comments remains dropped");
}

#ifndef _WIN32
TEST_CASE("save symlink") {
  const file symlink_file{ "symlink-config.ini" };
  const file target_file{
    "symlink-target.ini",
    "key = old",
  };

  std::error_code ec;
  std::filesystem::remove(symlink_file.path(), ec);
  REQUIRE(!std::filesystem::exists(symlink_file.path()));

  std::filesystem::create_symlink(target_file.path().filename(), symlink_file.path());
  REQUIRE(std::filesystem::is_symlink(std::filesystem::symlink_status(symlink_file.path())));

  ini::config c;
  c[""]["key"].set("new");
  CHECK_MESSAGE(!c.save(symlink_file.path(), comments_format), "save through symlink");
  CHECK_MESSAGE(std::filesystem::is_symlink(std::filesystem::symlink_status(symlink_file.path())), "symlink preserved");

  ini::config loaded;
  CHECK_MESSAGE(!loaded.load(target_file.path()), "symlink target loads");
  CHECK_MESSAGE(loaded[""]["key"].get() == "new", "symlink target updated");
}
#endif

TEST_CASE("save") {
  const file fixture_file{
    "save.ini",
    "old = value",
  };

  ini::config c;
  c[""]["root"].set("r");
  c["sec"]["key"].set("v");

  const text saved_text{
    "root = r",
    "",
    "[sec]",
    "key = v",
  };

  CHECK_MESSAGE(!c.save(fixture_file.path(), comments_format), "save succeeds");
  CHECK_MESSAGE(std::filesystem::exists(fixture_file.path()), "save target exists");
  CHECK_MESSAGE(fixture_file.read() == saved_text, "save writes exact text");

  ini::config loaded;
  CHECK_MESSAGE(!loaded.load(fixture_file.path()), "saved file loads");

  auto root = loaded.find("");
  CHECK_MESSAGE((root.find("root") && root.find("root").get() == "r"), "root round trip");

  auto section = loaded.find("sec");
  CHECK_MESSAGE((section.find("key") && section.find("key").get() == "v"), "section round trip");

  const auto target_dir = directory / "save";
  std::filesystem::create_directory(target_dir);
  REQUIRE(std::filesystem::is_directory(target_dir));

  ini::config failed_config;
  failed_config["s"]["k"].set("v");
  CHECK_MESSAGE(static_cast<bool>(failed_config.save(target_dir, comments_format)), "save over directory fails");
  CHECK_MESSAGE(std::filesystem::is_directory(target_dir), "failed save keeps target");
  std::filesystem::remove(target_dir);

  const file invalid_save_file{ "invalid-save.ini" };

  std::error_code ec;
  std::filesystem::remove(invalid_save_file.path(), ec);
  REQUIRE(!std::filesystem::exists(invalid_save_file.path()));

  ini::config invalid;
  ini::config moved{ std::move(invalid) };
  CHECK_MESSAGE(static_cast<bool>(invalid.save(invalid_save_file.path(), comments_format)),
    "invalid config save fails");
  CHECK_MESSAGE(!std::filesystem::exists(invalid_save_file.path()), "invalid config creates no file");
}

TEST_CASE("skipped comments") {
  const file skipped_section_file{
    "skipped-section-comments.ini",
    "[broken",
    "ignored = 1",
    "# about good",
    "[good]",
    "key = value",
  };

  ini::config c;
  CHECK_MESSAGE(!c.load(skipped_section_file.path()), "skipped section fixture loads");

  const text skipped_text{
    "# about good",
    "[good]",
    "key = value",
  };

  std::ostringstream os;
  c.save(os, comments_format);
  CHECK_MESSAGE(os.view() == skipped_text, "comment after invalid section attaches to next section");

  const file skipped_entry_file{
    "skipped-section-comments.ini",
    "[broken",
    "# dropped",
    "ignored = 1",
    "# kept",
    "[good]",
    "key = value",
  };

  CHECK_MESSAGE(!c.load(skipped_entry_file.path()), "skipped entry fixture loads");

  const text skipped_entry_text{
    "# kept",
    "[good]",
    "key = value",
  };

  std::ostringstream skipped_os;
  c.save(skipped_os, comments_format);
  CHECK_MESSAGE(skipped_os.view() == skipped_entry_text, "skipped entry clears earlier comments");

  const file blank_reset_file{
    "skipped-section-comments.ini",
    "[broken",
    "# dropped",
    "",
    "# kept",
    "[good]",
    "key = value",
  };

  CHECK_MESSAGE(!c.load(blank_reset_file.path()), "blank reset fixture loads");

  const text blank_text{
    "# kept",
    "[good]",
    "key = value",
  };

  std::ostringstream blank_os;
  c.save(blank_os, comments_format);
  CHECK_MESSAGE(blank_os.view() == blank_text, "blank resets skipped description");

  const file bad_file{
    "skipped-section-comments.ini",
    "[broken",
    "# first",
    "# bad \xFF",
    "# ignored",
    "[good]",
    "key = value",
  };

  CHECK_MESSAGE(!c.load(bad_file.path()), "invalid skipped comment fixture loads");

  const text bad_text{
    "[good]",
    "key = value",
  };

  std::ostringstream bad_os;
  c.save(bad_os, comments_format);
  CHECK_MESSAGE(bad_os.view() == bad_text, "invalid comment skips rest of skipped block");

  const auto check = [](const text& input_text, const text& expected_text) {
    ini::config config;
    std::istringstream is{ input_text.str() };
    CHECK_MESSAGE(!config.load(is), "skipped comment fixture loads");
    std::ostringstream os;
    config.save(os, comments_format);
    CHECK_MESSAGE(os.view() == expected_text, "skipped comment fixture saves");
  };

  check(
    text{
      "[broken",
      "# first",
      "a = 1",
      "b = 2",
      "# second",
      "[good]",
      "k = v",
      "",
    },
    text{
      "# second",
      "[good]",
      "k = v",
    });

  check(
    text{
      "[broken",
      "# first",
      "[broken2",
      "# second",
      "[good]",
      "k = v",
      "",
    },
    text{
      "# second",
      "[good]",
      "k = v",
    });

  check(
    text{
      "[broken",
      "# before",
      "[also broken",
      "# after",
      "[good]",
      "k = v",
      "",
    },
    text{
      "# after",
      "[good]",
      "k = v",
    });

  check(
    text{
      "[broken",
      "# first",
      "ignored = 1",
      "",
      "# second",
      "[good]",
      "k = v",
      "",
    },
    text{
      "# second",
      "[good]",
      "k = v",
    });

  check(
    text{
      "[broken",
      "# first",
      "ignored = 1",
      "# second",
      "",
    },
    text{
      "",
    });

  check(
    text{
      "[broken",
      "# first",
      "ignored = 1",
      "# bad \xFF",
      "# after",
      "[good]",
      "k = v",
    },
    text{
      "[good]",
      "k = v",
    });

  check(
    text{
      "[broken",
      "# bad \xFF",
      "# ignored",
      "ignored = 1",
      "# kept",
      "[good]",
      "k = v",
    },
    text{
      "# kept",
      "[good]",
      "k = v",
    });

  check(
    text{
      "[broken",
      "# first",
      "ignored = 1",
      "# bad \0"sv,
      "# after",
      "[good]",
      "k = v",
    },
    text{
      "[good]",
      "k = v",
    });
}

TEST_CASE("utf8 comments") {
  const file fixture_file{
    "utf8-comments.ini",
    "# section desc",
    "[sec] ; \xFF",
    "# entry desc",
    "key = value ; \xFF",
    "# lost block",
    "# bad \xFF",
    "# drop too",
    "lost = yes",
    "# keep after",
    "kept = yes",
  };

  ini::config c;
  CHECK_MESSAGE(!c.load(fixture_file.path()), "UTF-8 comment fixture loads");

  auto section = c.find("sec");
  CHECK_MESSAGE((section.find("key") && section.find("key").get() == "value"), "invalid inline comment keeps entry");
  CHECK_MESSAGE(section.find("lost").get() == "yes", "invalid comment block keeps later entry");
  CHECK_MESSAGE(section.find("kept").get() == "yes", "comment block resumes after entry");

  std::ostringstream os;
  c.save(os, comments_format);
  CHECK_MESSAGE(os.view().contains("section desc"), "section description kept");
  CHECK_MESSAGE(os.view().contains("entry desc"), "entry description kept");
  CHECK_MESSAGE(!os.view().contains("lost block"), "invalid comment clears block");
  CHECK_MESSAGE(!os.view().contains("drop too"), "invalid comment clears whole block");
  CHECK_MESSAGE(os.view().contains("keep after"), "comment block resumes after entry");
  CHECK_MESSAGE(!os.view().contains(static_cast<char>(0xFF)), "invalid bytes not written");
}

TEST_CASE("comment round trip") {
  const auto check = [](const text& input_text, const text& expected_text) {
    ini::config c;
    std::istringstream is{ input_text.str() };
    CHECK_MESSAGE(!c.load(is), "comment fixture loads");
    std::ostringstream os;
    c.save(os, comments_format);
    CHECK_MESSAGE(os.view() == expected_text, "comment fixture saves");
    ini::config reloaded;
    std::istringstream again_is{ os.str() };
    CHECK_MESSAGE(!reloaded.load(again_is), "saved comments reload");
    std::ostringstream again_os;
    reloaded.save(again_os, comments_format);
    CHECK_MESSAGE(again_os.view() == expected_text, "comment round trip is stable");
  };

  check(
    text{
      "# root comment",
    },
    text{
      "# root comment",
    });

  check(
    text{
      "# root comment",
      "",
      "root = value",
    },
    text{
      "# root comment",
      "",
      "root = value",
    });

  check(
    text{
      "# section comment",
      "[sec]",
    },
    text{
      "# section comment",
      "[sec]",
    });

  check(
    text{
      "[sec]",
      "# entry comment",
      "key = value",
    },
    text{
      "[sec]",
      "",
      "# entry comment",
      "key = value",
    });

  check(
    text{
      "# root comment",
      "",
      "root = value",
      "# section comment",
      "[sec]",
      "# entry comment",
      "key = value",
    },
    text{
      "# root comment",
      "",
      "root = value",
      "",
      "# section comment",
      "[sec]",
      "",
      "# entry comment",
      "key = value",
    });
}

// NOLINTEND(misc-const-correctness)

int main(int argc, char* argv[]) {
  doctest::Context context;
  context.setOption("no-intro", true);
  context.applyCommandLine(argc, argv);

  std::error_code ec;
  std::filesystem::create_directories(directory, ec);
  if (ec) {
    std::cerr << "ERROR: Could not create .test directory.\n";
    std::cerr.flush();
    return EXIT_FAILURE;
  }
  return context.run();
}
