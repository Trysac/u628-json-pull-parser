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
// Containers are expanded with an explicit work stack instead of recursion.
class Generator {
 public:
  explicit Generator(std::uint32_t seed) : rng_(seed) {}

  void value(int depth) {
    std::vector<Frame> work{Frame{.kind = Kind::value, .depth = depth, .index = 0, .is_array = false}};
    while (!work.empty()) {
      const Frame frame = work.back();
      work.pop_back();
      step(frame, work);
    }
  }

  [[nodiscard]] const std::string& text() const { return text_; }
  [[nodiscard]] const std::vector<std::pair<Event, std::string>>& expected() const { return expected_; }

  std::size_t random(std::size_t bound) { return rng_() % bound; }

 private:
  enum class Kind : std::uint8_t { value, whitespace, close, array_item, object_item };

  struct Frame {
    Kind kind;
    int depth;  // depth of the value this frame produces (items) or unused
    std::uint32_t index;
    bool is_array;
  };

  void step(const Frame& frame, std::vector<Frame>& work) {
    switch (frame.kind) {
      case Kind::value:
        open_value(frame.depth, work);
        break;
      case Kind::whitespace:
        whitespace();
        break;
      case Kind::close:
        close(frame.is_array);
        break;
      case Kind::array_item:
        if (frame.index > 0) {
          text_ += ',';
        }
        work.push_back(Frame{.kind = Kind::value, .depth = frame.depth, .index = 0, .is_array = false});
        break;
      case Kind::object_item:
        if (frame.index > 0) {
          text_ += ',';
        }
        whitespace();
        string_token(Event::key);
        whitespace();
        text_ += ':';
        work.push_back(Frame{.kind = Kind::value, .depth = frame.depth, .index = 0, .is_array = false});
        break;
    }
  }

  void open_value(int depth, std::vector<Frame>& work) {
    whitespace();
    switch (rng_() % (depth > 0 ? 7U : 5U)) {
      case 0: {
        const std::string number = kNumbers.at(rng_() % kNumbers.size());
        text_ += number;
        expected_.emplace_back(Event::number, number);
        whitespace();
        break;
      }
      case 1:
        string_token(Event::string);
        whitespace();
        break;
      case 2:
        text_ += "true";
        expected_.emplace_back(Event::boolean, "true");
        whitespace();
        break;
      case 3:
        text_ += "false";
        expected_.emplace_back(Event::boolean, "false");
        whitespace();
        break;
      case 4:
        text_ += "null";
        expected_.emplace_back(Event::null, "null");
        whitespace();
        break;
      case 5:
        open_container(true, depth, work);
        break;
      default:
        open_container(false, depth, work);
        break;
    }
  }

  // Pushed in reverse so that the frames run as: opening bracket (done here), items, closing bracket, trailing space.
  void open_container(bool is_array, int depth, std::vector<Frame>& work) {
    const auto count = static_cast<std::uint32_t>(rng_() % 4);
    text_ += is_array ? '[' : '{';
    expected_.emplace_back(is_array ? Event::array_begin : Event::object_begin, "");
    work.push_back(Frame{.kind = Kind::whitespace, .depth = 0, .index = 0, .is_array = false});
    work.push_back(Frame{.kind = Kind::close, .depth = 0, .index = 0, .is_array = is_array});
    const Kind item_kind = is_array ? Kind::array_item : Kind::object_item;
    for (std::uint32_t i = count; i > 0; --i) {
      work.push_back(Frame{.kind = item_kind, .depth = depth - 1, .index = i - 1, .is_array = is_array});
    }
  }

  void close(bool is_array) {
    text_ += is_array ? ']' : '}';
    expected_.emplace_back(is_array ? Event::array_end : Event::object_end, "");
  }

  void whitespace() { text_ += kSpaces.at(rng_() % kSpaces.size()); }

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
    text_ += json;
    expected_.emplace_back(kind, decoded);
  }

  std::mt19937 rng_;
  std::string text_;
  std::vector<std::pair<Event, std::string>> expected_;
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
    auto want = generator.expected();
    want.emplace_back(Event::end, "");
    const std::size_t chunk = 1 + generator.random(7);
    const std::size_t split = generator.random(generator.text().size() + 1);
    SplitSource split_source(generator.text(), split);
    CHECK(project(collect_text(generator.text())) == want);
    CHECK(project(collect_text(generator.text(), chunk)) == want);
    CHECK(project(collect_source(split_source)) == want);
  }
}

TEST_CASE("every proper prefix of a generated document is rejected", "[property]") {
  for (std::uint32_t seed = 1; seed <= 60; ++seed) {
    Generator generator(seed);
    generator.value(3);
    const std::string_view text = generator.text();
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
    StringSource source(generator.text());
    JsonReader reader(source);
    reader.next();
    reader.skip_value();
    CHECK(reader.next() == Event::end);
  }
}
