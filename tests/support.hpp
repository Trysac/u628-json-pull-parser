#pragma once

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "trysac/json_pull_parser/json_reader.hpp"

namespace jp_test {

using trysac::json_pull_parser::Event;
using trysac::json_pull_parser::JsonReader;
using trysac::json_pull_parser::ParseError;
using trysac::json_pull_parser::ReaderOptions;
using trysac::json_pull_parser::Source;
using trysac::json_pull_parser::StringSource;

struct Item {
  Event event;
  std::string text;
  std::string path;
  bool operator==(const Item&) const = default;
};

/// A source that delivers the first `split` bytes in one read and the rest in the next ones.
class SplitSource : public Source {
 public:
  SplitSource(std::string_view data, std::size_t split) : data_(data), split_(split) {}
  std::size_t read(char* buffer, std::size_t capacity) override {
    const std::size_t limit = pos_ < split_ ? split_ - pos_ : data_.size() - pos_;
    const std::size_t n = std::min({capacity, limit, data_.size() - pos_});
    data_.substr(pos_, n).copy(buffer, n);
    pos_ += n;
    return n;
  }

 private:
  std::string_view data_;
  std::size_t split_;
  std::size_t pos_ = 0;
};

inline std::vector<Item> collect_source(Source& source, ReaderOptions options = {}) {
  JsonReader reader(source, options);
  std::vector<Item> out;
  for (;;) {
    const Event event = reader.next();
    out.push_back(Item{.event = event, .text = std::string(reader.text()), .path = reader.path()});
    if (event == Event::end) {
      return out;
    }
  }
}

inline std::vector<Item> collect_text(std::string_view text, std::size_t chunk = static_cast<std::size_t>(-1),
                                      ReaderOptions options = {}) {
  StringSource source(text, chunk);
  return collect_source(source, options);
}

inline std::vector<Event> events_of(const std::vector<Item>& items) {
  std::vector<Event> out;
  out.reserve(items.size());
  for (const Item& item : items) {
    out.push_back(item.event);
  }
  return out;
}

inline void drain(std::string_view text, ReaderOptions options = {}) {
  StringSource source(text);
  JsonReader reader(source, options);
  while (reader.next() != Event::end) {
  }
}

inline bool accepts(std::string_view text) {
  try {
    drain(text);
    return true;
  } catch (const ParseError&) {
    return false;
  }
}

inline ParseError error_of(std::string_view text, ReaderOptions options = {}) {
  try {
    drain(text, options);
  } catch (const ParseError& error) {
    return error;
  }
  throw std::logic_error("expected a ParseError");
}

/// The text of the second event, which is the first string of an array such as `["x"]`.
inline std::string string_value(std::string_view text) {
  StringSource source(text);
  JsonReader reader(source);
  reader.next();
  reader.next();
  return std::string(reader.text());
}

}  // namespace jp_test
