#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <charconv>
#include <cstdint>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "support.hpp"
#include "trysac/json_pull_parser/json_reader.hpp"

using namespace jp_test;
namespace jp = trysac::json_pull_parser;

TEST_CASE("events of a small document", "[reader]") {
  const auto items = collect_text(R"({"a":[1,true]})");
  const std::vector<Event> want{
      Event::object_begin, Event::key,       Event::array_begin, Event::number,
      Event::boolean,      Event::array_end, Event::object_end,  Event::end,
  };
  CHECK(events_of(items) == want);
  CHECK(items.at(1).text == "a");
  CHECK(items.at(1).path == "/a");
  CHECK(items.at(3).text == "1");
  CHECK(items.at(3).path == "/a/0");
  CHECK(items.at(4).text == "true");
  CHECK(items.at(4).path == "/a/1");
  CHECK(items.at(7).path.empty());
}

TEST_CASE("event names joined", "[reader]") {
  std::string joined;
  for (const Event event : events_of(collect_text(R"({"a":[1,true]})"))) {
    joined += joined.empty() ? "" : " ";
    joined += jp::to_string(event);
  }
  CHECK(joined == "object_begin key array_begin number boolean array_end object_end end");
}

TEST_CASE("std::nullopt and std::from_chars on numbers", "[number]") {
  StringSource source("[12345678901234567890,2.5]");
  JsonReader reader(source);
  reader.next();
  reader.next();
  CHECK(reader.as_int64() == std::nullopt);
  reader.next();
  const std::string text(reader.text());
  double expected = 0;
  std::from_chars(text.data(), std::to_address(text.end()), expected);
  CHECK(reader.as_double() == expected);
}

TEST_CASE("scalars at the top level and event names", "[reader]") {
  CHECK(events_of(collect_text(" null ")) == std::vector<Event>{Event::null, Event::end});
  CHECK(events_of(collect_text("false")) == std::vector<Event>{Event::boolean, Event::end});
  CHECK(events_of(collect_text("-0.5E-2")) == std::vector<Event>{Event::number, Event::end});
  CHECK(events_of(collect_text("\"s\"")) == std::vector<Event>{Event::string, Event::end});
  CHECK(events_of(collect_text("{}")) == std::vector<Event>{Event::object_begin, Event::object_end, Event::end});
  CHECK(jp::to_string(Event::object_begin) == "object_begin");
  CHECK(jp::to_string(Event::object_end) == "object_end");
  CHECK(jp::to_string(Event::array_begin) == "array_begin");
  CHECK(jp::to_string(Event::array_end) == "array_end");
  CHECK(jp::to_string(Event::key) == "key");
  CHECK(jp::to_string(Event::string) == "string");
  CHECK(jp::to_string(Event::number) == "number");
  CHECK(jp::to_string(Event::boolean) == "boolean");
  CHECK(jp::to_string(Event::null) == "null");
  CHECK(jp::to_string(Event::end) == "end");
  CHECK(jp::to_string(static_cast<Event>(99)) == "unknown");
}

TEST_CASE("next keeps returning end", "[reader]") {
  StringSource source("[]");
  JsonReader reader(source);
  CHECK(reader.next() == Event::array_begin);
  CHECK(reader.next() == Event::array_end);
  CHECK(reader.next() == Event::end);
  CHECK(reader.next() == Event::end);
}

TEST_CASE("any division into chunks gives the same events", "[reader][chunks]") {
  const std::string sample = R"({"k\u00e9y":[1,-2.5e+3,"x\ud83d\ude00y","é",true,false,null,{}],"b":{"c":[[]]}})";
  const auto whole = collect_text(sample);
  CHECK(whole.size() > 20);
  CHECK(collect_text(sample, 1) == whole);
  for (std::size_t chunk = 1; chunk <= sample.size(); ++chunk) {
    CHECK(collect_text(sample, chunk) == whole);
  }
  for (std::size_t split = 0; split <= sample.size(); ++split) {
    SplitSource source(sample, split);
    CHECK(collect_source(source) == whole);
  }
}

TEST_CASE("documents larger than the internal buffer", "[reader]") {
  std::string text = "[";
  for (int i = 0; i < 5000; ++i) {
    text += (i == 0 ? "" : ",");
    text += std::to_string(i);
  }
  text += ']';
  const auto items = collect_text(text);
  CHECK(items.size() == 5003);
  CHECK(items.at(5000).text == "4999");
  std::istringstream stream(text);
  jp::StreamSource source(stream);
  CHECK(collect_source(source) == items);
}

TEST_CASE("a bad stream is an io error", "[reader]") {
  std::istringstream stream("[1]");
  stream.setstate(std::ios::badbit);
  jp::StreamSource source(stream);
  JsonReader reader(source);
  try {
    reader.next();
    FAIL("expected an error");
  } catch (const ParseError& error) {
    CHECK(error.code() == "io");
  }
}

TEST_CASE("numbers keep their raw text", "[number]") {
  StringSource source(R"([12345678901234567890,123,-9223372036854775808,1.5,1e400,2E2,-0])");
  JsonReader reader(source);
  reader.next();
  reader.next();
  CHECK(reader.text() == "12345678901234567890");
  CHECK_FALSE(reader.as_int64().has_value());
  CHECK(reader.as_double() == std::optional<double>(12345678901234567890.0));
  reader.next();
  CHECK(reader.as_int64() == std::optional<std::int64_t>(123));
  reader.next();
  CHECK(reader.as_int64() == std::optional<std::int64_t>(INT64_MIN));
  reader.next();
  CHECK_FALSE(reader.as_int64().has_value());
  CHECK(reader.as_double() == std::optional<double>(1.5));
  reader.next();
  CHECK_FALSE(reader.as_double().has_value());
  reader.next();
  CHECK_FALSE(reader.as_int64().has_value());
  CHECK(reader.as_double() == std::optional<double>(200.0));
  reader.next();
  CHECK(reader.as_int64() == std::optional<std::int64_t>(0));
}

TEST_CASE("number accessors need a number", "[number]") {
  StringSource source(R"(["x"])");
  JsonReader reader(source);
  CHECK_THROWS_AS(reader.as_int64(), ParseError);
  reader.next();
  reader.next();
  try {
    static_cast<void>(reader.as_double());
    FAIL("expected an error");
  } catch (const ParseError& error) {
    CHECK(error.code() == "usage");
  }
}

TEST_CASE("escapes are decoded to UTF-8", "[string]") {
  const auto [input, want] = GENERATE(table<std::string, std::string>({
      {R"(["\u0041"])", "A"},
      {R"(["\ud83d\ude00"])", "\xF0\x9F\x98\x80"},
      {R"(["\u00e9"])", "\xC3\xA9"},
      {R"(["\u20ac"])", "\xE2\x82\xAC"},
      {R"(["\"\\\/\b\f\n\r\t"])", "\"\\/\b\f\n\r\t"},
      {"[\"\xC3\xA9\"]", "\xC3\xA9"},
      {"[\"\xE2\x82\xAC\"]", "\xE2\x82\xAC"},
      {"[\"\xF0\x9F\x98\x80\"]", "\xF0\x9F\x98\x80"},
      {"[\"\xF4\x8F\xBF\xBF\"]", "\xF4\x8F\xBF\xBF"},
      {R"(["\u0000"])", std::string(1, '\0')},
  }));
  CHECK(string_value(input) == want);
}

TEST_CASE("a surrogate pair gives 4 bytes", "[string]") { CHECK(string_value(R"(["\ud83d\ude00"])").size() == 4); }

TEST_CASE("bad strings are errors with a code", "[string]") {
  const auto [input, code] = GENERATE(table<std::string, std::string>({
      {R"(["\ud83d"])", "lone_surrogate"},
      {R"(["\ude00"])", "lone_surrogate"},
      {R"(["\ud83dx"])", "lone_surrogate"},
      {R"(["\ud83d\u0041"])", "lone_surrogate"},
      {R"(["\ud83d\n"])", "lone_surrogate"},
      {"[\"\xFF\"]", "invalid_utf8"},
      {"[\"\xC0\x80\"]", "invalid_utf8"},
      {"[\"\xE0\x80\x80\"]", "invalid_utf8"},
      {"[\"\xED\xA0\x80\"]", "invalid_utf8"},
      {"[\"\xF4\x90\x80\x80\"]", "invalid_utf8"},
      {"[\"\x80\"]", "invalid_utf8"},
      {"[\"\xC3\"]", "invalid_utf8"},
      {"[\"\xC3", "invalid_utf8"},
      {R"(["\x"])", "invalid_escape"},
      {R"(["\u12G4"])", "invalid_escape"},
      {R"(["\u00)", "invalid_escape"},
      {"[\"a\nb\"]", "syntax"},
      {R"(["abc)", "syntax"},
  }));
  CHECK(error_of(input).code() == code);
}

TEST_CASE("invalid documents are errors", "[syntax]") {
  const std::string text =
      GENERATE(as<std::string>{}, "01", "1.", "+1", "NaN", "[1,]", "[1] // comment", "/* comment */ [1]", "[1] 2", "",
               "   ", "[", "{", "{\"a\"}", "{\"a\":1,}", "{,}", "[,1]", "tru", "truex", "nul", "-", "1e", "1e+", "-01",
               "[1 2]", "{\"a\" 1}", "{1:2}", "\xEF\xBB\xBF[]", "]", "}", "[}", "{]", "[1,2", "{\"a\":1 \"b\":2}",
               "[\"a\"x]", "-NaN", "[1]]", "2.e3", ".5", "1.5.5");
  CHECK_THROWS_AS(drain(text), ParseError);
  CHECK_FALSE(accepts(text));
}

TEST_CASE("a NUL byte outside a string is an error", "[syntax]") {
  CHECK_FALSE(accepts(std::string("[1\0]", 4)));
  CHECK_FALSE(accepts(std::string("\0", 1)));
}

TEST_CASE("valid neighbours are accepted", "[syntax]") {
  const std::string text = GENERATE(as<std::string>{}, "0", "-0", "1.0", "1e5", "1E+5", "[ ]", " [ 1 , 2 ] \r\n",
                                    "{\"a\" : { } }", "[[],{}]", "[0.5,-0.5e-5]", "\"\"", "{\"\":\"\"}");
  CHECK(accepts(text));
}

TEST_CASE("errors have offset, line and column", "[syntax]") {
  auto error = error_of("01");
  CHECK(error.offset() == 1);
  CHECK(error.line() == 1);
  CHECK(error.column() == 2);
  error = error_of("[1,\n]");
  CHECK(error.offset() == 4);
  CHECK(error.line() == 2);
  CHECK(error.column() == 1);
  error = error_of("1.");
  CHECK(error.offset() == 2);
  CHECK(error.column() == 3);
  error = error_of("[1,]");
  CHECK(error.offset() == 3);
  CHECK(error.column() == 4);
  error = error_of("+1");
  CHECK(error.offset() == 0);
  CHECK(error.column() == 1);
  error = error_of("[1] x");
  CHECK(error.offset() == 4);
  CHECK(error.column() == 5);
  CHECK(std::string(error.what()).find("line 1") != std::string::npos);
  CHECK(error.code() == "syntax");
}

TEST_CASE("a skipped value is still checked", "[skip]") {
  StringSource source(R"({"a":[1,2,,3],"b":1})");
  JsonReader reader(source);
  CHECK(reader.next() == Event::object_begin);
  CHECK(reader.next() == Event::key);
  CHECK(reader.next() == Event::array_begin);
  CHECK_THROWS_AS(reader.skip_value(), ParseError);
}

TEST_CASE("skip_value jumps over a value", "[skip]") {
  StringSource source(R"({"a":[1,{"x":[2]}],"b":3,"c":{"d":[]},"e":4})");
  JsonReader reader(source);
  reader.next();
  reader.next();
  CHECK(reader.next() == Event::array_begin);
  reader.skip_value();
  CHECK(reader.path() == "/a");
  CHECK(reader.next() == Event::key);
  CHECK(reader.text() == "b");
  CHECK(reader.path() == "/b");
  CHECK(reader.next() == Event::number);
  reader.skip_value();
  CHECK(reader.next() == Event::key);
  reader.skip_value();
  CHECK(reader.next() == Event::key);
  CHECK(reader.text() == "e");
  CHECK(reader.next() == Event::number);
  CHECK(reader.next() == Event::object_end);
  CHECK(reader.next() == Event::end);
}

TEST_CASE("skip_value on a key skips its value", "[skip]") {
  StringSource source(R"({"a":{"b":[1]}})");
  JsonReader reader(source);
  reader.next();
  reader.next();
  reader.skip_value();
  CHECK(reader.next() == Event::object_end);
}

TEST_CASE("skip_value without a value is a usage error", "[skip]") {
  StringSource source("[1]");
  JsonReader reader(source);
  CHECK_THROWS_AS(reader.skip_value(), ParseError);
  reader.next();
  reader.next();
  reader.next();
  CHECK_THROWS_AS(reader.skip_value(), ParseError);
  reader.next();
  CHECK_THROWS_AS(reader.skip_value(), ParseError);
  StringSource unfinished("[[1");
  JsonReader other(unfinished);
  other.next();
  other.next();
  CHECK_THROWS_AS(other.skip_value(), ParseError);
}

TEST_CASE("max_depth is enforced and named", "[limits]") {
  ReaderOptions options;
  options.max_depth = 3;
  CHECK_NOTHROW(drain("[[[1]]]", options));
  const auto error = error_of("[[[[1]]]]", options);
  CHECK(error.code() == "max_depth");
  CHECK(std::string(error.what()).find("max_depth") != std::string::npos);
  CHECK(error_of("{\"a\":{\"b\":{\"c\":{}}}}", options).code() == "max_depth");
  CHECK_NOTHROW(drain(std::string(512, '[') + std::string(512, ']')));
  CHECK(error_of(std::string(513, '[') + std::string(513, ']')).code() == "max_depth");
}

TEST_CASE("max_token_bytes is enforced and named", "[limits]") {
  ReaderOptions options;
  options.max_token_bytes = 5;
  CHECK_NOTHROW(drain(R"(["abcde"])", options));
  const auto error = error_of(R"(["abcdef"])", options);
  CHECK(error.code() == "max_token_bytes");
  CHECK(std::string(error.what()).find("max_token_bytes") != std::string::npos);
  CHECK(error_of("[123456]", options).code() == "max_token_bytes");
  CHECK(error_of(R"({"abcdef":1})", options).code() == "max_token_bytes");
  options.max_token_bytes = 3;
  CHECK(error_of(R"(["\ud83d\ude00"])", options).code() == "max_token_bytes");
  CHECK(ReaderOptions{}.max_token_bytes == 1048576);
  CHECK(ReaderOptions{}.max_depth == 512);
}

TEST_CASE("path is a JSON Pointer", "[path]") {
  StringSource source(R"({"items":[0,1,2,{"name":"x"}],"a/b":1,"c~d":[true]})");
  JsonReader reader(source);
  CHECK(reader.path().empty());
  std::vector<std::string> paths;
  for (Event e = reader.next(); e != Event::end; e = reader.next()) {
    paths.push_back(reader.path());
  }
  const std::vector<std::string> want{
      "",         "/items", "/items", "/items/0", "/items/1", "/items/2", "/items/3", "/items/3/name", "/items/3/name",
      "/items/3", "/items", "/a~1b",  "/a~1b",    "/c~0d",    "/c~0d",    "/c~0d/0",  "/c~0d",         "",
  };
  CHECK(paths == want);
}

TEST_CASE("text of events without text is empty", "[reader]") {
  StringSource source(R"([null,false,"s"])");
  JsonReader reader(source);
  reader.next();
  CHECK(reader.text().empty());
  reader.next();
  CHECK(reader.text() == "null");
  reader.next();
  CHECK(reader.text() == "false");
  reader.next();
  CHECK(reader.text() == "s");
  reader.next();
  CHECK(reader.text().empty());
}

TEST_CASE("string source clamps a zero chunk", "[reader]") { CHECK(events_of(collect_text("[1]", 0)).size() == 4); }

TEST_CASE("small hand-written cases from the public suite style", "[reader]") {
  CHECK(accepts("[]"));
  CHECK(accepts("{\"a\":\"b\"}"));
  CHECK(accepts("[\"\\u0060\\u012a\\u12AB\"]"));
  CHECK_FALSE(accepts("[\f]"));
  CHECK_FALSE(accepts("[1,,2]"));
  CHECK_FALSE(accepts("{'a':1}"));
  CHECK_FALSE(accepts("[\"\t\"]"));
  CHECK_FALSE(accepts("[-]"));
  CHECK_FALSE(accepts("[1+2]"));
}
