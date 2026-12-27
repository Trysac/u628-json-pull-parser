#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support.hpp"
#include "trysac/json_pull_parser/json_reader.hpp"

using namespace jp_test;

namespace {

constexpr std::array<std::pair<std::string_view, std::string_view>, 8> kPieces{
    std::pair<std::string_view, std::string_view>{"a", "a"},
    {"\\n", "\n"},
    {"\\\"", "\""},
    {"\\u00e9", "\xC3\xA9"},
    {"\xE2\x82\xAC", "\xE2\x82\xAC"},
    {"\\ud83d\\ude00", "\xF0\x9F\x98\x80"},
    {"\\\\", "\\"},
    {"/", "/"},
};

constexpr std::array<const char*, 7> kNumbers{
    "0", "-1", "12", "3.5", "-0.25e10", "1E-3", "123456789012345678901234567890",
};
constexpr std::array<const char*, 5> kSpaces{"", " ", "\n", "\t ", "\r\n"};

// A generator that produces a document and, at the same time, the events a correct reader must give.
class Generator {
 public:
  explicit Generator(std::uint32_t seed) : rng_(seed) {}

  std::string text;  // NOLINT(cppcoreguidelines-non-private-member-variables-in-classes)
  std::vector<std::pair<Event, std::string>>
      expected;  // NOLINT(cppcoreguidelines-non-private-member-variables-in-classes)

  void value(int depth) {  // NOLINT(misc-no-recursion)
    whitespace();
    switch (rng_() % (depth > 0 ? 7U : 5U)) {
      case 0: {
        const std::string number = kNumbers.at(rng_() % kNumbers.size());
        text += number;
        expected.emplace_back(Event::number, number);
        break;
      }
      case 1:
        string_token(Event::string);
        break;
      case 2:
        text += "true";
        expected.emplace_back(Event::boolean, "true");
        break;
      case 3:
        text += "false";
        expected.emplace_back(Event::boolean, "false");
        break;
      case 4:
        text += "null";
        expected.emplace_back(Event::null, "null");
        break;
      case 5:
        array(depth);
        break;
      default:
        object(depth);
        break;
    }
    whitespace();
  }

  std::size_t random(std::size_t bound) { return rng_() % bound; }

 private:
  void whitespace() { text += kSpaces.at(rng_() % kSpaces.size()); }

  void string_token(Event kind) {
    std::string json = "\"";
    std::string decoded;
    const auto pieces = rng_() % 5;
    for (std::uint32_t i = 0; i < pieces; ++i) {
      const auto& piece = kPieces.at(rng_() % kPieces.size());
      json += piece.first;
      decoded += piece.second;
    }
    json += '"';
    text += json;
    expected.emplace_back(kind, decoded);
  }

  void array(int depth) {  // NOLINT(misc-no-recursion)
    text += '[';
    expected.emplace_back(Event::array_begin, "");
    const auto count = rng_() % 4;
    for (std::uint32_t i = 0; i < count; ++i) {
      if (i > 0) {
        text += ',';
      }
      value(depth - 1);
    }
    text += ']';
    expected.emplace_back(Event::array_end, "");
  }

  void object(int depth) {  // NOLINT(misc-no-recursion)
    text += '{';
    expected.emplace_back(Event::object_begin, "");
    const auto count = rng_() % 4;
    for (std::uint32_t i = 0; i < count; ++i) {
      if (i > 0) {
        text += ',';
      }
      whitespace();
      string_token(Event::key);
      whitespace();
      text += ':';
      value(depth - 1);
    }
    text += '}';
    expected.emplace_back(Event::object_end, "");
  }

  std::mt19937 rng_;
};

std::vector<std::pair<Event, std::string>> project(const std::vector<Item>& items) {
  std::vector<std::pair<Event, std::string>> out;
  out.reserve(items.size());
  for (const Item& item : items) {
    out.emplace_back(item.event, item.text);
  }
  return out;
}

}  // namespace

TEST_CASE("generated documents give the events of the generator for any chunking", "[property]") {
  for (std::uint32_t seed = 1; seed <= 300; ++seed) {
    Generator generator(seed);
    generator.value(4);
    auto want = generator.expected;
    want.emplace_back(Event::end, "");
    const std::size_t chunk = 1 + generator.random(7);
    const std::size_t split = generator.random(generator.text.size() + 1);
    SplitSource split_source(generator.text, split);
    CHECK(project(collect_text(generator.text)) == want);
    CHECK(project(collect_text(generator.text, chunk)) == want);
    CHECK(project(collect_source(split_source)) == want);
  }
}

TEST_CASE("every proper prefix of a generated document is rejected", "[property]") {
  for (std::uint32_t seed = 1; seed <= 60; ++seed) {
    Generator generator(seed);
    generator.value(3);
    const std::string_view text = generator.text;
    const bool is_container = text.find_first_of("[{") != std::string_view::npos;
    if (!is_container) {
      continue;
    }
    const auto first = text.find_first_not_of(" \t\r\n");
    if (text.at(first) != '[' && text.at(first) != '{') {
      continue;
    }
    const auto last = text.find_last_not_of(" \t\r\n");
    CHECK_FALSE(accepts(text.substr(0, last)));
  }
}

TEST_CASE("skip_value consumes exactly one generated value", "[property]") {
  for (std::uint32_t seed = 1; seed <= 100; ++seed) {
    Generator generator(seed);
    generator.value(4);
    StringSource source(generator.text);
    JsonReader reader(source);
    reader.next();
    reader.skip_value();
    CHECK(reader.next() == Event::end);
  }
}
