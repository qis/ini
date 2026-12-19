#define DOCTEST_CONFIG_IMPLEMENT
#if defined(_MSC_VER) && !defined(__clang__)
#define DOCTEST_CONFIG_USE_STD_HEADERS
#endif
#include "doctest.h"
import ini;
import std;

// NOLINTBEGIN(misc-const-correctness)

static std::filesystem::path g_directory;

static constexpr ini::config::format compact_format{ .comments = false };
static constexpr ini::config::format comments_format{ .comments = true };

static std::ofstream make_ofstream(const std::filesystem::path& path) {
  std::ofstream file;
  file.exceptions(std::ofstream::failbit | std::ofstream::badbit);
  file.open(path, std::ios::binary | std::ios::trunc);
  return file;
}

static std::ifstream make_ifstream(const std::filesystem::path& path) {
  std::ifstream file;
  file.exceptions(std::ifstream::failbit | std::ifstream::badbit);
  file.open(path, std::ios::binary);
  return file;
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

TEST_CASE("entry") {
  ini::config config;
  auto section = config["test"];
  auto entry = section["test"];

  SUBCASE("get bool") {
    auto& e = entry;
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

  SUBCASE("get real") {
    auto& e = entry;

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

  SUBCASE("get integer") {
    auto& e = entry;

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

  SUBCASE("get string") {
    auto& e = entry;
    e.set(std::string_view{ "  hello  " });
    CHECK_MESSAGE(e.get() == "hello", "set trims whitespace");
    e.set(std::string{ "world" });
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
    e.set(std::string{ "abcdef" });
    const auto view = e.get();
    e.set(view);
    CHECK_MESSAGE(e.get() == "abcdef", "overlapping whole view");
    e.set(e.get().substr(1, 3));
    CHECK_MESSAGE(e.get() == "bcd", "overlapping subview");
    e.set(std::string_view{});
    CHECK_MESSAGE(e.get().empty(), "empty view clears string");
    CHECK_MESSAGE(e.name() == "test", "section entry name");
  }

  SUBCASE("set real") {
    auto& e = entry;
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

  SUBCASE("set integer") {
    auto& e = entry;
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

  SUBCASE("set value rules") {
    auto& e = entry;

    e.set(std::string{ "  alpha  " });
    CHECK_MESSAGE(e.get() == "alpha", "trim string");
    e.set(std::string{ " beta " });
    CHECK_MESSAGE(e.get() == "beta", "trim string with spaces");
    e.set(std::string_view{ "  gamma  " });
    CHECK_MESSAGE(e.get() == "gamma", "trim string_view");
    e.set("  delta  ");
    CHECK_MESSAGE(e.get() == "delta", "trim const char");
    e.set(std::string{ " epsilon\t\f\b\v " });
    CHECK_MESSAGE(e.get() == "epsilon", "trim whitespace controls");
    e.set(std::string{ "plain" });
    CHECK_MESSAGE(e.get() == "plain", "plain string");
    e.set(std::string_view{ "plain view" });
    CHECK_MESSAGE(e.get() == "plain view", "plain string_view");
    e.set("  overlap  ");
    e.set(e.get());
    CHECK_MESSAGE(e.get() == "overlap", "overlapping view");

    e.set("keep");
    CHECK_MESSAGE(!e.set(std::string_view{ "a;b" }), "reject semicolon");
    CHECK_MESSAGE(!e.set("a#b"), "reject hash");
    CHECK_MESSAGE(!e.set(std::string{ "a\rb" }), "reject carriage return");
    CHECK_MESSAGE(!e.set(std::string{ "a\nb" }), "reject newline");
    CHECK_MESSAGE(!e.set(std::string_view{ "a\0b", 3 }), "reject NUL");
    CHECK_MESSAGE(e.get() == "keep", "failed set leaves value unchanged");
  }

  SUBCASE("clear") {
    auto& e = entry;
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
    auto& e = entry;
    e.set(true);
    const auto view = e.get();
    e.set(view.substr(1));
    CHECK_MESSAGE(e.get() == "rue", "string_view variant overlap");
  }

  SUBCASE("bool word case") {
    auto& e = entry;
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
    auto& e = entry;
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
    auto& e = entry;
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
    auto& e = entry;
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
    auto& e = entry;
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
    auto& e = entry;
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
    auto& e = entry;
    CHECK_MESSAGE(e.set(true), "set bool returns true");
    CHECK_MESSAGE(e.set(1.5f), "set float returns true");
    CHECK_MESSAGE(e.set(1.5), "set double returns true");
    CHECK_MESSAGE(e.set(std::int64_t{ 1 }), "set integer returns true");
    CHECK_MESSAGE(e.set(std::string_view{ "text" }), "set string_view returns true");
    CHECK_MESSAGE(e.set(std::string{ "text" }), "set string returns true");
    CHECK_MESSAGE(e.set("text"), "set const char returns true");
    CHECK_MESSAGE(e.set(static_cast<const char*>(nullptr)), "set null clears and returns true");
    CHECK_MESSAGE(e.clear(), "clear returns true");

    const std::string invalid_utf8(1uz, '\xFF');
    e.set("keep");
    CHECK_MESSAGE(!e.set(invalid_utf8), "set string rejects invalid UTF-8");
    CHECK_MESSAGE(!e.set(std::string_view{ invalid_utf8 }), "set string_view rejects invalid UTF-8");
    CHECK_MESSAGE(e.get() == "keep", "invalid UTF-8 set leaves value unchanged");

    CHECK_MESSAGE(!ini::entry{}.set(true), "invalid entry set returns false");
    CHECK_MESSAGE(!ini::entry{}.clear(), "invalid entry clear returns false");
    CHECK_MESSAGE(!ini::section{}.clear(), "invalid section clear returns false");
  }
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
  CHECK_MESSAGE(!e.set(std::string_view{ "x" }), "invalid entry set view returns false");
  CHECK_MESSAGE(!e.set(std::string{ "x" }), "invalid entry set string returns false");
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
  std::ostringstream out;
  CHECK_MESSAGE(static_cast<bool>(invalid.save(out)), "invalid config save fails");
  CHECK_MESSAGE(out.str().empty(), "invalid config writes nothing");
}

TEST_CASE("empty") {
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

TEST_CASE("invalid defaults") {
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

  std::ostringstream out;
  out << entry;
  CHECK_MESSAGE(out.str() == "key = value", "entry view stream output");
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

TEST_CASE("error codes") {
  static_assert(std::is_error_code_enum_v<ini::errc>);
  const std::error_code ec = ini::errc::internal;
  CHECK_MESSAGE(ini::category().name() == std::string_view{ "ini" }, "ini category name");
  CHECK_MESSAGE(ec.category() == ini::category(), "ini error category");
  CHECK_MESSAGE(ec.message() == "Unexpected exception", "ini error message");
  CHECK_MESSAGE(ec == ini::make_error_code(ini::errc::internal), "ini make_error_code");
  CHECK_MESSAGE(ini::make_error_code(ini::errc::invalid_encoding).message() == "Invalid encoding",
    "ini encoding error message");
  CHECK_MESSAGE((std::error_code{ 123, ini::category() }.message() == "Unknown error"), "unknown error message");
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
  const std::string_view nul_section{ "S\0C", 3 };
  CHECK_MESSAGE(!c[nul_section], "NUL in section name rejected");
  CHECK_MESSAGE(!c["A[B]"], "brackets in section name rejected");
  auto equal_section = c["a=b"];
  CHECK_MESSAGE(equal_section.name() == "a=b", "equal section name allowed");
  CHECK_MESSAGE(!c["SEC"][""], "empty entry name rejected");
  CHECK_MESSAGE(!c["SEC"]["a=b"], "equal entry name rejected");
  CHECK_MESSAGE(!c["SEC"][" K"], "leading entry whitespace rejected");
  CHECK_MESSAGE(!c["SEC"]["K "], "trailing entry whitespace rejected");
  CHECK_MESSAGE(!c["SEC"]["K#Y"], "hash in entry name rejected");
  CHECK_MESSAGE(!c["SEC"]["K;Y"], "semicolon in entry name rejected");
  const std::string_view nul_entry{ "K\0Y", 3 };
  CHECK_MESSAGE(!c["SEC"][nul_entry], "NUL in entry name rejected");
  CHECK_MESSAGE(!c["SEC"]["[K]"], "leading bracket entry name rejected");

  auto bracket_entry = c["SEC"]["K[E]Y"];
  CHECK_MESSAGE(bracket_entry.name() == "k[e]y", "interior brackets stored lowercase");
  bracket_entry.set("value");
  CHECK_MESSAGE(c["SEC"]["k[e]y"].get() == "value", "bracket entry lookup folds case");
  const std::string invalid_utf8(1uz, '\xFF');
  CHECK_MESSAGE(!c[invalid_utf8], "invalid UTF-8 section name rejected");
  CHECK_MESSAGE(!c["SEC"][invalid_utf8], "invalid UTF-8 entry name rejected");
}

TEST_CASE("value equals") {
  ini::config api;
  api["sec"]["a"].set("b=c");
  CHECK_MESSAGE(api["sec"]["a"].get() == "b=c", "API value with equals");
  std::ostringstream saved;
  CHECK_MESSAGE(!api.save(saved, compact_format), "save value with equals");
  CHECK_MESSAGE(saved.str() == "[sec]\na = b=c\n", "saved value with equals");

  std::istringstream input{ "[sec]\na=b=c\n" };
  ini::config loaded;
  CHECK_MESSAGE(!loaded.load(input), "load value with equals");
  CHECK_MESSAGE(loaded["sec"]["a"].get() == "b=c", "loaded value with equals");
  CHECK_MESSAGE(loaded["sec"]["a"].name() == "a", "only first equals splits name");
}

TEST_CASE("write") {
  ini::config empty;
  std::ostringstream empty_out;
  CHECK_MESSAGE(!empty.save(empty_out, compact_format), "save returns success");
  CHECK_MESSAGE(empty_out.str().empty(), "empty config writes nothing");

  ini::config c;
  c[""]["root"].set("r");
  auto section = c["sec"];
  section["key"].set("value");
  c["empty"];
  std::ostringstream out;
  c.save(out, compact_format);
  CHECK_MESSAGE(out.str() == "root = r\n\n[sec]\nkey = value\n\n[empty]\n", "write layout");

  std::ostringstream streamed;
  streamed << c;
  std::ostringstream default_out;
  c.save(default_out, ini::config::format{});
  CHECK_MESSAGE(streamed.str() == default_out.str(), "operator<< uses default format");

  ini::config first;
  first["sec"];
  std::ostringstream first_out;
  first.save(first_out, compact_format);
  CHECK_MESSAGE(first_out.str() == "[sec]\n", "first section has no leading blank");

  ini::config empty_value;
  empty_value[""]["empty"].set("");
  std::ostringstream empty_value_out;
  empty_value.save(empty_value_out, compact_format);
  CHECK_MESSAGE(empty_value_out.str() == "empty =\n", "empty value written");
}

TEST_CASE("file helpers") {
  const auto missing = g_directory / "missing-open.ini";
  std::error_code ignored;
  std::filesystem::remove(missing, ignored);
  CHECK_THROWS_AS(make_ifstream(missing), std::ios_base::failure);
  CHECK_THROWS_AS(make_ofstream(g_directory), std::ios_base::failure);
}

TEST_CASE("write alignment") {
  const auto path = g_directory / "alignment.ini";
  // clang-format off
  make_ofstream(path)
    << "[short] ; section\na = 1 ; one\nlonger = 22\nx = 3 ; three\n\n"
    << "# entry description\nz = 4 ; four\n[longer-section] ; long\n";
  // clang-format on

  ini::config c;
  CHECK_MESSAGE(!c.load(path), "alignment fixture loads");

  std::ostringstream out;
  c.save(out, comments_format);

  // clang-format off
  CHECK_MESSAGE(out.str() ==
    "[short]      ; section\n"
    "a = 1        ; one\n"
    "longer = 22\n"
    "x = 3        ; three\n"
    "\n"
    "# entry description\n"
    "z = 4  ; four\n"
    "\n"
    "[longer-section]  ; long\n",
    "inline alignment per block");
  // clang-format on

  std::ostringstream compact;
  c.save(compact, compact_format);

  // clang-format off
  CHECK_MESSAGE(compact.str() ==
    "[short]\n"
    "a = 1\n"
    "longer = 22\n"
    "x = 3\n"
    "z = 4\n"
    "\n"
    "[longer-section]\n",
    "descriptions omitted without comments");
  // clang-format on

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

TEST_CASE("long alignment") {
  const auto path = g_directory / "long-alignment.ini";
  const std::string long_value(81, 'x');
  make_ofstream(path) << "[s]\nshort = 1 ; short comment\nlong = " << long_value << " ; long comment\n";

  ini::config c;
  CHECK_MESSAGE(!c.load(path), "long alignment fixture loads");
  std::ostringstream out;
  c.save(out, comments_format);
  CHECK_MESSAGE(out.str() == "[s]\nshort = 1  ; short comment\nlong = " + long_value + "  ; long comment\n",
    "over-limit lines do not widen alignment");

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

TEST_CASE("entry section spacing") {
  const auto path = g_directory / "entry-section-spacing.ini";
  make_ofstream(path) << "[video]\n[audio]\n[long section name 1]\nk=v\n";
  ini::config c;
  CHECK_MESSAGE(!c.load(path), "entry section fixture loads");
  std::ostringstream out;
  c.save(out, compact_format);
  CHECK_MESSAGE(out.str() == "[video]\n[audio]\n\n[long section name 1]\nk = v\n",
    "sections with entries are separated");

  std::ostringstream commented;
  c.save(commented, comments_format);
  CHECK_MESSAGE(commented.str() == "[video]\n[audio]\n\n[long section name 1]\nk = v\n",
    "entry section spacing ignores comments");

  const auto first_path = g_directory / "entry-section-first.ini";
  make_ofstream(first_path) << "[long section name 1]\nk=v\n";
  ini::config first;
  CHECK_MESSAGE(!first.load(first_path), "first entry section fixture loads");
  std::ostringstream first_out;
  first.save(first_out, compact_format);
  CHECK_MESSAGE(first_out.str() == "[long section name 1]\nk = v\n", "first section has no leading blank");
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  std::filesystem::remove(first_path, ignored);
}

TEST_CASE("section comment alignment") {
  const auto path = g_directory / "section-comment-alignment.ini";
  make_ofstream(path) << "[video] ; one\n[audio longer] ; two\n[long section name 1] ; three\nk=v\n";
  ini::config c;
  CHECK_MESSAGE(!c.load(path), "section comment fixture loads");
  std::ostringstream out;
  c.save(out, comments_format);
  CHECK_MESSAGE(out.str() ==
                  "[video]         ; one\n"
                  "[audio longer]  ; two\n"
                  "\n"
                  "[long section name 1]  ; three\n"
                  "k = v\n",
    "sections align, entry sections start a new block");
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

TEST_CASE("write cross alignment") {
  const auto shared_path = g_directory / "alignment-shared.ini";
  make_ofstream(shared_path) << "[long section name] ; section comment\nk=v ; entry comment\n";
  ini::config shared;
  CHECK_MESSAGE(!shared.load(shared_path), "shared block fixture loads");
  std::ostringstream shared_out;
  shared.save(shared_out, comments_format);
  CHECK_MESSAGE(shared_out.str() ==
                  "[long section name]  ; section comment\n"
                  "k = v                ; entry comment\n",
    "sections and entries share alignment");

  const auto reset_path = g_directory / "alignment-reset.ini";
  make_ofstream(reset_path)
    << "[long section name] ; section comment\n; resets comment alignment\nk=v ; entry comment\n";
  ini::config reset;
  CHECK_MESSAGE(!reset.load(reset_path), "reset block fixture loads");
  std::ostringstream reset_out;
  reset.save(reset_out, comments_format);
  CHECK_MESSAGE(reset_out.str() ==
                  "[long section name]  ; section comment\n"
                  "\n"
                  "# resets comment alignment\n"
                  "k = v  ; entry comment\n",
    "description resets alignment");

  std::error_code ignored;
  std::filesystem::remove(shared_path, ignored);
  std::filesystem::remove(reset_path, ignored);
}

TEST_CASE("unicode width") {
  const auto path = g_directory / "unicode-width.ini";
  make_ofstream(path) << "[s] ; section\nk = 😀 ; entry\n";
  ini::config c;
  CHECK_MESSAGE(!c.load(path), "unicode width fixture loads");
  std::ostringstream out;
  c.save(out, comments_format);
  CHECK_MESSAGE(out.str() == "[s]     ; section\nk = 😀  ; entry\n", "emoji width is two columns");

  const auto cjk_path = g_directory / "unicode-cjk.ini";
  make_ofstream(cjk_path) << "[s] ; section\nk = 统一码 ; entry\n";
  ini::config cjk;
  CHECK_MESSAGE(!cjk.load(cjk_path), "CJK width fixture loads");
  std::ostringstream cjk_out;
  cjk.save(cjk_out, comments_format);
  CHECK_MESSAGE(cjk_out.str() == "[s]         ; section\nk = 统一码  ; entry\n", "CJK width is two columns");

  const auto combining_path = g_directory / "unicode-combining.ini";
  make_ofstream(combining_path) << "[s] ; section\nk = 3́3 ; entry\n";
  ini::config combining;
  CHECK_MESSAGE(!combining.load(combining_path), "combining width fixture loads");
  std::ostringstream combining_out;
  combining.save(combining_out, comments_format);
  CHECK_MESSAGE(combining_out.str() == "[s]     ; section\nk = 3́3  ; entry\n", "combining mark is zero width");

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  std::filesystem::remove(cjk_path, ignored);
  std::filesystem::remove(combining_path, ignored);
}

TEST_CASE("fuzz round trip") {
  const auto path = g_directory / "fuzz.ini";
  std::mt19937 rng{ 0xC0FFEE };  // NOLINT(bugprone-random-generator-seed)
  const auto pick = [&](std::size_t count) {
    return rng() % count;
  };

  const std::string_view sections[] = { "alpha", "beta", "a=b", "Mixed", "empty" };
  const std::string_view keys[] = { "key", "KeyName", "gpu[0]", "a b", "long-key" };
  const std::string_view values[] = { "one", "two", "one=two", "π", "value with space", "=leading", "" };

  for (int i = 0; i < 128; ++i) {
    std::string input;
    const auto section_count = 1 + pick(5);
    for (std::size_t s = 0; s < section_count; ++s) {
      if (pick(3) == 0) {
        input += "# section description\n";
      }
      input += '[';
      input += sections[pick(std::size(sections))];
      input += ']';
      if (pick(3) == 0) {
        input += " ; section comment";
      }
      input += '\n';
      const auto entry_count = pick(7);
      for (std::size_t e = 0; e < entry_count; ++e) {
        if (pick(4) == 0) {
          input += "# entry description\n";
        }
        input += keys[pick(std::size(keys))];
        input += " = ";
        input += values[pick(std::size(values))];
        if (pick(4) == 0) {
          input += " ; entry comment";
        }
        input += '\n';
      }
      input += '\n';
    }
    make_ofstream(path).write(input.data(), static_cast<std::streamsize>(input.size()));

    ini::config first;
    CHECK_MESSAGE(!first.load(path), "fuzz fixture loads");

    std::ostringstream first_text;
    first.save(first_text, comments_format);
    make_ofstream(path) << first_text.str();

    ini::config second;
    CHECK_MESSAGE(!second.load(path), "fuzz output reloads");

    std::ostringstream second_text;
    second.save(second_text, comments_format);
    CHECK_MESSAGE(first_text.str() == second_text.str(), "fuzz round trip is stable");
  }

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

TEST_CASE("stream errors") {
  ini::config c;
  c[""]["keep"].set("value");

  std::istringstream too_large{ "abc" };
  CHECK_MESSAGE(c.load(too_large, 2) == std::make_error_code(std::errc::value_too_large), "stream limit fails");
  CHECK_MESSAGE(c[""]["keep"].get() == "value", "limited load keeps state");

  std::istringstream bad;
  bad.setstate(std::ios::failbit);
  CHECK_MESSAGE(c.load(bad) == std::make_error_code(std::errc::io_error), "failed load stream");

  std::ostringstream failed;
  failed.setstate(std::ios::failbit);
  CHECK_MESSAGE(c.save(failed) == std::make_error_code(std::errc::io_error), "failed save stream");
}

TEST_CASE("stream load") {
  std::istringstream source{ "# root desc\nroot = r\n[sec]\nkey = value\n" };
  ini::config c;
  CHECK_MESSAGE(!c.load(source), "stream load succeeds");
  CHECK_MESSAGE(c[""]["root"].get() == "r", "stream root entry");
  CHECK_MESSAGE(c["sec"]["key"].get() == "value", "stream section entry");

  std::istringstream limited{ "root = r\n" };
  CHECK_MESSAGE(!c.load(limited, 9), "limited stream load succeeds");
  CHECK_MESSAGE(c[""]["root"].get() == "r", "limited stream root entry");

  c["old"]["key"].set("value");
  std::istringstream oversized{ "root = r\nignored = no\n" };
  CHECK_MESSAGE(c.load(oversized, 9) == std::make_error_code(std::errc::value_too_large), "oversized stream fails");
  CHECK_MESSAGE(c["old"]["key"].get() == "value", "oversized load keeps state");

  std::istringstream empty;
  CHECK_MESSAGE(!c.load(empty, 0), "zero limit empty stream succeeds");
  CHECK_MESSAGE(!c.contains("old"), "empty stream replaces state");
}

TEST_CASE("load") {
  const auto path = g_directory / "load.ini";
  make_ofstream(path) << "\xEF\xBB\xBFroot = r\n[ A ] ; c\nx = 1 ; xc\n[a] ; c\ny = 2\n";

  ini::config c;
  const auto ec = c.load(path);
  CHECK_MESSAGE(!ec, "load succeeds");
  CHECK_MESSAGE(c.contains("a"), "loaded section");

  auto section = c.find("a");
  CHECK_MESSAGE(section.name() == "a", "loaded section stored lowercase");
  CHECK_MESSAGE((section.find("x") && section.find("x").get() == "1"), "loaded entry");
  CHECK_MESSAGE((section.find("y") && section.find("y").get() == "2"), "merged entry");

  auto root = c.find("");
  CHECK_MESSAGE((root.find("root") && root.find("root").get() == "r"), "loaded root entry");

  std::ostringstream out;
  c.save(out, comments_format);
  CHECK_MESSAGE(out.str().find("[a]    ; c") != std::string::npos, "section comment written");
  CHECK_MESSAGE(out.str().find("x = 1  ; xc") != std::string::npos, "entry comment written");

  std::ostringstream compact;
  c.save(compact, compact_format);
  CHECK_MESSAGE(compact.str().find("[a]") != std::string::npos, "named section written");
  CHECK_MESSAGE(compact.str().find(';') == std::string::npos, "compact omits comments");
  CHECK_MESSAGE(compact.str().find("[]") == std::string::npos, "compact omits anonymous sections");

  const auto invalid_path = g_directory / "load-invalid.ini";
  // clang-format off
  make_ofstream(invalid_path)
    << "root = r\n# should drop with invalid section\n[broken\nignored = 1\n"
    << "# should drop inside broken\n[good] ; c\nkey = value\n"
    << "bad[name] = nope\nignored2 = 2\n[ok]\nkey2 = value2\n"
    << "[trailing] junk\nignored3 = 3\n[emptykey]\n# should drop with invalid entry\n= nope\nignored4 = 4\n"
    << "[commentbefore]\nkey ; x = value\nignored5 = 5\n"
    << "[blank]\n# should drop before blank\n\nignored6 = 6\n"
    << "[after]\nok = yes\n[repeat] ; c\nr1 = 1\n[broken2\nr2 = 2\n"
    << "[repeat] ; c\nr3 = 3\n[dup] ; c\nk = first\nk = second\n";
  // clang-format on

  const auto utf8_path = g_directory / "load-utf8.ini";
  // clang-format off
  make_ofstream(utf8_path)
    << "[bad\xFF]\nignored = 1\n[good]\nbad = \xFF\n\xFF = nope\nok = yes\n"
    << "# bad \xFF\nafter = no\n";
  // clang-format on

  ini::config invalid;
  CHECK_MESSAGE(!invalid.load(invalid_path), "invalid load succeeds");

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

  std::ostringstream invalid_out;
  invalid.save(invalid_out, comments_format);
  CHECK_MESSAGE(invalid_out.str().find("should drop with invalid section") == std::string::npos,
    "invalid section drops preceding comments");
  CHECK_MESSAGE(invalid_out.str().find("should drop inside broken") != std::string::npos,
    "comments after invalid section reach the next section");
  CHECK_MESSAGE(invalid_out.str().find("should drop before blank") == std::string::npos,
    "blank line drops pending comments");
  CHECK_MESSAGE(invalid_out.str().find("should drop with invalid entry") == std::string::npos,
    "invalid entry drops preceding comments");

  ini::config utf8;
  CHECK_MESSAGE(!utf8.load(utf8_path), "invalid UTF-8 load succeeds");
  CHECK_MESSAGE(!utf8.contains("bad"), "invalid UTF-8 section skipped");

  auto utf8_good = utf8.find("good");
  const std::string invalid_name(1uz, '\xFF');
  CHECK_MESSAGE(!utf8_good.find(invalid_name), "invalid UTF-8 entry name dropped");
  CHECK_MESSAGE(!utf8_good.find("bad"), "invalid UTF-8 value dropped");
  CHECK_MESSAGE((utf8_good.find("ok") && utf8_good.find("ok").get() == "yes"), "invalid UTF-8 entry dropped");
  CHECK_MESSAGE((utf8_good.find("after") && utf8_good.find("after").get() == "no"), "invalid UTF-8 comment dropped");

  ini::config old;
  old["s"]["k"].set("v");
  const auto missing_path = g_directory / "load-missing.ini";
  {
    std::error_code ignored;
    std::filesystem::remove(missing_path, ignored);
  }
  const auto missing = old.load(missing_path);
  CHECK_MESSAGE(static_cast<bool>(missing), "missing load fails");
  CHECK_MESSAGE(old["s"]["k"].get() == "v", "failed load keeps state");
  CHECK_MESSAGE(static_cast<bool>(old.load(g_directory)), "directory load fails");

  const auto reject_bom = [](const std::filesystem::path& path, std::string content, std::string_view message) {
    make_ofstream(path).write(content.data(), static_cast<std::streamsize>(content.size()));
    ini::config bom;
    bom["s"]["k"].set("v");
    const auto ec = bom.load(path);
    CHECK_MESSAGE(ec == ini::make_error_code(ini::errc::invalid_encoding), message);
    CHECK_MESSAGE(bom["s"]["k"].get() == "v", message);
  };
  const auto empty_path = g_directory / "load-empty.ini";
  make_ofstream(empty_path);
  ini::config empty_config;
  empty_config["s"]["k"].set("v");
  CHECK_MESSAGE(!empty_config.load(empty_path), "empty load succeeds");
  CHECK_MESSAGE(!empty_config.contains("s"), "empty load replaces state");

  const auto bom16 = g_directory / "load-bom16.ini";
  const auto bom32 = g_directory / "load-bom32.ini";
  reject_bom(bom16, "\xFF\xFEx = y\n", "UTF-16 BOM rejected");
  reject_bom(bom32, std::string{ "\x00\x00\xFE\xFFx = y\n", 10 }, "UTF-32 BOM rejected");

  const auto crlf_path = g_directory / "load-crlf.ini";
  make_ofstream(crlf_path) << "# root desc\r\nroot = r\r\n[sec]\r\nkey = v";
  ini::config crlf;
  CHECK_MESSAGE(!crlf.load(crlf_path), "CRLF load succeeds");
  auto crlf_root = crlf.find("");
  CHECK_MESSAGE((crlf_root.find("root") && crlf_root.find("root").get() == "r"), "CRLF root entry");
  auto crlf_section = crlf.find("sec");
  CHECK_MESSAGE((crlf_section.find("key") && crlf_section.find("key").get() == "v"), "CRLF entry");
  std::ostringstream crlf_out;
  crlf.save(crlf_out, comments_format);
  CHECK_MESSAGE(crlf_out.str() == "# root desc\nroot = r\n\n[sec]\nkey = v\n", "CRLF comments round trip");

  const auto nul_path = g_directory / "load-nul.ini";
  std::string nul_content = "root = a";
  nul_content.push_back('\0');
  nul_content += "ignored = b\n";
  make_ofstream(nul_path).write(nul_content.data(), static_cast<std::streamsize>(nul_content.size()));
  ini::config nul;
  CHECK_MESSAGE(!nul.load(nul_path), "NUL load succeeds");
  CHECK_MESSAGE(!nul[""].find("root"), "NUL invalidates line");
  CHECK_MESSAGE(!nul.contains("ignored"), "NUL content ignored");

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  std::filesystem::remove(invalid_path, ignored);
  std::filesystem::remove(utf8_path, ignored);
  std::filesystem::remove(empty_path, ignored);
  std::filesystem::remove(bom16, ignored);
  std::filesystem::remove(bom32, ignored);
  std::filesystem::remove(crlf_path, ignored);
  std::filesystem::remove(nul_path, ignored);
}

TEST_CASE("nul") {
  const auto path = g_directory / "load-nul-parts.ini";
  std::string content = "# bad ";
  content.push_back('\0');
  content += "\n[bad";
  content.push_back('\0');
  content += "]\n[good] ; ";
  content.push_back('\0');
  content += "\nbad";
  content.push_back('\0');
  content += " = nope\nvalue = ";
  content.push_back('\0');
  content += "\nkept = yes ; ";
  content.push_back('\0');
  content += "\n";
  make_ofstream(path).write(content.data(), static_cast<std::streamsize>(content.size()));

  ini::config c;
  CHECK_MESSAGE(!c.load(path), "NUL parts fixture loads");
  CHECK_MESSAGE(!c.find("bad"), "NUL in section name drops section");
  auto good = c.find("good");
  const std::string nul_name{ "bad\0", 4 };
  CHECK_MESSAGE(!good.find(nul_name), "NUL in entry name drops entry");
  CHECK_MESSAGE(!good.find("value"), "NUL in value drops entry");
  CHECK_MESSAGE((good.find("kept") && good.find("kept").get() == "yes"), "NUL in inline comment keeps entry");

  std::ostringstream out;
  c.save(out, comments_format);
  CHECK_MESSAGE(out.str().find("[good]") != std::string::npos, "NUL in section inline comment keeps section");
  CHECK_MESSAGE(out.str().find(';') == std::string::npos, "NUL in inline comments dropped");
  CHECK_MESSAGE(out.str().find("bad") == std::string::npos, "NUL in comments remains dropped");

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

TEST_CASE("skipped section comments") {
  const auto path = g_directory / "skipped-section-comments.ini";
  make_ofstream(path) << "[broken\nignored = 1\n# about good\n[good]\nkey = value\n";
  ini::config c;
  CHECK_MESSAGE(!c.load(path), "skipped section fixture loads");
  std::ostringstream out;
  c.save(out, comments_format);
  CHECK_MESSAGE(out.str() == "# about good\n[good]\nkey = value\n",
    "comment after invalid section attaches to next section");

  make_ofstream(path) << "[broken\n# dropped\nignored = 1\n# kept\n[good]\nkey = value\n";
  CHECK_MESSAGE(!c.load(path), "skipped entry fixture loads");
  std::ostringstream skipped_out;
  c.save(skipped_out, comments_format);
  CHECK_MESSAGE(skipped_out.str() == "# kept\n[good]\nkey = value\n", "skipped entry clears earlier comments");

  make_ofstream(path) << "[broken\n# dropped\n\n# kept\n[good]\nkey = value\n";
  CHECK_MESSAGE(!c.load(path), "blank reset fixture loads");
  std::ostringstream blank_out;
  c.save(blank_out, comments_format);
  CHECK_MESSAGE(blank_out.str() == "# kept\n[good]\nkey = value\n", "blank resets skipped description");

  std::string bad = "[broken\n# first\n# bad ";
  bad += '\xFF';
  bad += "\n# ignored\n[good]\nkey = value\n";
  make_ofstream(path).write(bad.data(), static_cast<std::streamsize>(bad.size()));
  CHECK_MESSAGE(!c.load(path), "invalid skipped comment fixture loads");
  std::ostringstream bad_out;
  c.save(bad_out, comments_format);
  CHECK_MESSAGE(bad_out.str() == "[good]\nkey = value\n", "invalid comment skips rest of skipped block");

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

TEST_CASE("skipped comments reset") {
  const auto check = [](std::string_view input, std::string_view expected) {
    ini::config c;
    std::istringstream in{ std::string{ input } };
    CHECK_MESSAGE(!c.load(in), "skipped comment fixture loads");
    std::ostringstream out;
    c.save(out, comments_format);
    CHECK_MESSAGE(out.str() == expected, "skipped comment fixture saves");
  };

  check("[broken\n# first\na = 1\nb = 2\n# second\n[good]\nk = v\n", "# second\n[good]\nk = v\n");
  check("[broken\n# first\n[broken2\n# second\n[good]\nk = v\n", "# second\n[good]\nk = v\n");
  check("[broken\n# before\n[also broken\n# after\n[good]\nk = v\n", "# after\n[good]\nk = v\n");
  check("[broken\n# first\nignored = 1\n\n# second\n[good]\nk = v\n", "# second\n[good]\nk = v\n");
  check("[broken\n# first\nignored = 1\n# second\n", "");

  std::string bad = "[broken\n# first\nignored = 1\n# bad ";
  bad += '\xFF';
  bad += "\n# after\n[good]\nk = v\n";
  check(bad, "[good]\nk = v\n");

  bad = "[broken\n# bad ";
  bad += '\xFF';
  bad += "\n# ignored\nignored = 1\n# kept\n[good]\nk = v\n";
  check(bad, "# kept\n[good]\nk = v\n");

  std::string nul = "[broken\n# first\nignored = 1\n# bad ";
  nul.push_back('\0');
  nul += "\n# after\n[good]\nk = v\n";
  check(nul, "[good]\nk = v\n");
}

TEST_CASE("utf8 comments") {
  const auto path = g_directory / "utf8-comments.ini";
  {
    auto file = make_ofstream(path);
    std::string content = "# section desc\n[sec] ; ";
    content += '\xFF';
    content += "\n# entry desc\nkey = value ; ";
    content += '\xFF';
    content += "\n# lost block\n# bad ";
    content += '\xFF';
    content += "\n# drop too\nlost = yes\n# keep after\nkept = yes\n";
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
  }

  ini::config c;
  CHECK_MESSAGE(!c.load(path), "UTF-8 comment fixture loads");
  auto section = c.find("sec");
  CHECK_MESSAGE((section.find("key") && section.find("key").get() == "value"), "invalid inline comment keeps entry");
  CHECK_MESSAGE(section.find("lost").get() == "yes", "invalid comment block keeps later entry");
  CHECK_MESSAGE(section.find("kept").get() == "yes", "comment block resumes after entry");

  std::ostringstream out;
  c.save(out, comments_format);
  CHECK_MESSAGE(out.str().find("section desc") != std::string::npos, "section description kept");
  CHECK_MESSAGE(out.str().find("entry desc") != std::string::npos, "entry description kept");
  CHECK_MESSAGE(out.str().find("lost block") == std::string::npos, "invalid comment clears block");
  CHECK_MESSAGE(out.str().find("drop too") == std::string::npos, "invalid comment clears whole block");
  CHECK_MESSAGE(out.str().find("keep after") != std::string::npos, "comment block resumes after entry");
  CHECK_MESSAGE(out.str().find(static_cast<char>(0xFF)) == std::string::npos, "invalid bytes not written");

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

TEST_CASE("comment round trip") {
  const auto check = [](std::string_view input, std::string_view expected) {
    ini::config c;
    std::istringstream in{ std::string{ input } };
    CHECK_MESSAGE(!c.load(in), "comment fixture loads");
    std::ostringstream out;
    c.save(out, comments_format);
    CHECK_MESSAGE(out.str() == expected, "comment fixture saves");

    ini::config reloaded;
    std::istringstream again{ out.str() };
    CHECK_MESSAGE(!reloaded.load(again), "saved comments reload");
    std::ostringstream out_again;
    reloaded.save(out_again, comments_format);
    CHECK_MESSAGE(out_again.str() == expected, "comment round trip is stable");
  };

  check("# root comment\n", "# root comment\n");
  check("# root comment\n\nroot = value\n", "# root comment\n\nroot = value\n");
  check("# section comment\n[sec]\n", "# section comment\n[sec]\n");
  check("[sec]\n# entry comment\nkey = value\n", "[sec]\n\n# entry comment\nkey = value\n");
  check("# root comment\n\nroot = value\n# section comment\n[sec]\n# entry comment\nkey = value\n",
    "# root comment\n\nroot = value\n\n# section comment\n[sec]\n\n# entry comment\nkey = value\n");
}

TEST_CASE("format") {
  ini::config c;
  c[""]["key"].set("v");

  std::ostringstream out;
  c.save(out, { .bom = true, .crlf = true, .comments = false });
  CHECK_MESSAGE(out.str() == "\xEF\xBB\xBFkey = v\r\n", "write BOM and CRLF");

  ini::config empty;
  std::ostringstream empty_out;
  empty.save(empty_out, { .bom = true, .crlf = true });
  CHECK_MESSAGE(empty_out.str() == "\xEF\xBB\xBF", "empty write emits BOM only");

  const auto path = g_directory / "format.ini";
  CHECK_MESSAGE(!c.save(path, { .bom = true, .crlf = true, .comments = false }), "save format");

  auto file = make_ifstream(path);
  std::ostringstream saved;
  saved << file.rdbuf();
  CHECK_MESSAGE(saved.str() == "\xEF\xBB\xBFkey = v\r\n", "save BOM and CRLF");

  const auto default_path = g_directory / "format-default.ini";
  CHECK_MESSAGE(!c.save(default_path), "default save format");

  auto default_file = make_ifstream(default_path);
  std::ostringstream default_saved;
  default_saved << default_file.rdbuf();
#ifdef _WIN32
  CHECK_MESSAGE(default_saved.str() == "\xEF\xBB\xBFkey = v\r\n", "Windows save defaults");
#else
  CHECK_MESSAGE(default_saved.str() == "key = v\n", "POSIX save defaults");
#endif

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  std::filesystem::remove(default_path, ignored);
}

#ifndef _WIN32
TEST_CASE("save symlink") {
  const auto target = g_directory / "symlink-target.ini";
  const auto link = g_directory / "symlink-config.ini";
  std::error_code ec;
  std::filesystem::remove(link, ec);
  std::filesystem::remove(target, ec);
  make_ofstream(target) << "key = old\n";
  std::filesystem::create_symlink(std::filesystem::absolute(target), link, ec);
  CHECK_MESSAGE(!ec, "symlink fixture");

  ini::config c;
  c[""]["key"].set("new");
  CHECK_MESSAGE(!c.save(link, comments_format), "save through symlink");
  CHECK_MESSAGE(std::filesystem::is_symlink(std::filesystem::symlink_status(link)), "symlink preserved");

  ini::config loaded;
  CHECK_MESSAGE(!loaded.load(target), "symlink target loads");
  CHECK_MESSAGE(loaded[""]["key"].get() == "new", "symlink target updated");

  std::filesystem::remove(link, ec);
  std::filesystem::remove(target, ec);
}
#endif

TEST_CASE("save") {
  const auto path = g_directory / "save.ini";
  make_ofstream(path) << "old = value\n";

  ini::config c;
  c[""]["root"].set("r");
  c["sec"]["key"].set("v");
  CHECK_MESSAGE(!c.save(path, comments_format), "save succeeds");
  CHECK_MESSAGE(std::filesystem::exists(path), "save target exists");

  auto saved = make_ifstream(path);
  std::ostringstream saved_text;
  saved_text << saved.rdbuf();
  CHECK_MESSAGE(saved_text.str() == "root = r\n\n[sec]\nkey = v\n", "save writes exact text");

  ini::config loaded;
  CHECK_MESSAGE(!loaded.load(path), "saved file loads");
  auto root = loaded.find("");
  CHECK_MESSAGE((root.find("root") && root.find("root").get() == "r"), "root round trip");
  auto section = loaded.find("sec");
  CHECK_MESSAGE((section.find("key") && section.find("key").get() == "v"), "section round trip");

  std::error_code ignored;
  std::filesystem::remove(path, ignored);

  const auto target_dir = g_directory / "save-dir";
  std::filesystem::create_directory(target_dir, ignored);
  ini::config failed;
  failed["s"]["k"].set("v");
  CHECK_MESSAGE(static_cast<bool>(failed.save(target_dir, comments_format)), "save over directory fails");
  CHECK_MESSAGE(std::filesystem::is_directory(target_dir), "failed save keeps target");
  std::filesystem::remove(target_dir, ignored);

  const auto invalid_path = g_directory / "invalid-save.ini";
  std::filesystem::remove(invalid_path, ignored);
  ini::config invalid;
  ini::config moved{ std::move(invalid) };
  CHECK_MESSAGE(static_cast<bool>(invalid.save(invalid_path, comments_format)), "invalid config save fails");
  CHECK_MESSAGE(!std::filesystem::exists(invalid_path), "invalid config creates no file");
}

TEST_CASE("config clear") {
  ini::config c;
  c["s"]["k"].set("v");
  c.clear();
  CHECK_MESSAGE(static_cast<bool>(c), "clear leaves valid config");
  CHECK_MESSAGE(!c.contains("s"), "clear removes sections");
  CHECK_MESSAGE(c.find("").name().empty(), "clear leaves empty root");
}

TEST_CASE("remove") {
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

TEST_CASE("write descriptions") {
  const auto path = g_directory / "write-descriptions.ini";
  // clang-format off
  make_ofstream(path)
    << "# first section\n[a]\n# entry one\none = 1 ; one\ntwo = 2\n"
    << "# last entry\nthree = 3\n[four]\nfive = 5\n";
  // clang-format on

  ini::config c;
  CHECK_MESSAGE(!c.load(path), "description fixture loads");
  std::ostringstream out;
  c.save(out, comments_format);

  // clang-format off
  CHECK_MESSAGE(out.str() ==
    "# first section\n[a]\n\n# entry one\none = 1  ; one\n\ntwo = 2\n\n"
    "# last entry\nthree = 3\n\n[four]\nfive = 5\n",
    "description blank lines");
  // clang-format off

  std::ostringstream compact;
  c.save(compact, compact_format);
  CHECK_MESSAGE(compact.str() == "[a]\none = 1\ntwo = 2\nthree = 3\n\n[four]\nfive = 5\n",
    "description blank lines omitted with comments");

  const auto last_path = g_directory / "write-last-description.ini";
  make_ofstream(last_path) << "[z]\n# last\nx = 1\n";

  ini::config last;
  CHECK_MESSAGE(!last.load(last_path), "last description fixture loads");
  std::ostringstream last_out;
  last.save(last_out, comments_format);
  CHECK_MESSAGE(last_out.str() == "[z]\n\n# last\nx = 1\n", "no trailing blank after description entry");

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  std::filesystem::remove(last_path, ignored);
}

TEST_CASE("empty descriptions") {
  const auto path = g_directory / "empty-descriptions.ini";
  make_ofstream(path) << "#\nfirst = false ;\n\n# kept\nfirst = true ; An empty in-line comment is removed.\n";
  ini::config c;
  CHECK_MESSAGE(!c.load(path), "empty description fixture loads");
  std::ostringstream out;
  c.save(out, comments_format);
  CHECK_MESSAGE(out.str() == "# kept\nfirst = true  ; An empty in-line comment is removed.\n",
    "all-empty description is removed");
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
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

// NOLINTEND(misc-const-correctness)

int main(int argc, char* argv[]) {
  doctest::Context context;
  context.setOption("no-intro", true);
  context.applyCommandLine(argc, argv);

  g_directory = ".test";

  std::error_code ec;
  std::filesystem::create_directories(g_directory, ec);
  if (ec) {
    std::cerr << "ERROR: Could not create .test directory.\n";
    std::cerr.flush();
    return EXIT_FAILURE;
  }
  return context.run();
}
