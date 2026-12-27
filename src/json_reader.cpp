#include "trysac/json_pull_parser/json_reader.hpp"

#include <algorithm>
#include <charconv>
#include <memory>
#include <system_error>
#include <utility>

namespace trysac::json_pull_parser {

namespace {

constexpr std::size_t kBufferSize = 4096;

bool is_digit(int c) { return c >= '0' && c <= '9'; }

int hex_value(int c) {
  if (is_digit(c)) {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

}  // namespace

std::string_view to_string(Event event) noexcept {
  switch (event) {
    case Event::object_begin:
      return "object_begin";
    case Event::object_end:
      return "object_end";
    case Event::array_begin:
      return "array_begin";
    case Event::array_end:
      return "array_end";
    case Event::key:
      return "key";
    case Event::string:
      return "string";
    case Event::number:
      return "number";
    case Event::boolean:
      return "boolean";
    case Event::null:
      return "null";
    case Event::end:
      return "end";
  }
  return "unknown";
}

ParseError::ParseError(std::string code, const std::string& message, std::size_t offset, std::size_t line,
                       std::size_t column)
    : std::runtime_error(message + " (line " + std::to_string(line) + ", column " + std::to_string(column) + ")"),
      code_(std::move(code)),
      offset_(offset),
      line_(line),
      column_(column) {}

StringSource::StringSource(std::string_view data, std::size_t max_chunk)
    : data_(data), max_chunk_(std::max<std::size_t>(1, max_chunk)) {}

std::size_t StringSource::read(char* buffer, std::size_t capacity) {
  const std::size_t n = std::min({capacity, max_chunk_, data_.size()});
  data_.copy(buffer, n);
  data_.remove_prefix(n);
  return n;
}

std::size_t StreamSource::read(char* buffer, std::size_t capacity) {
  stream_->read(buffer, static_cast<std::streamsize>(capacity));
  if (stream_->bad()) {
    throw ParseError("io", "read error on the input stream", 0, 0, 0);
  }
  return static_cast<std::size_t>(stream_->gcount());
}

JsonReader::JsonReader(Source& source, ReaderOptions options)
    : source_(&source),
      options_(options),
      buffer_(kBufferSize, options.resource),
      frames_(options.resource),
      token_(options.resource),
      path_(options.resource) {}

void JsonReader::fail(const char* code, const char* message) const {
  throw ParseError(code, message, offset_, line_, column_);
}

int JsonReader::peek() {
  if (pos_ == len_) {
    if (eof_) {
      return -1;
    }
    len_ = std::min(source_->read(buffer_.data(), buffer_.size()), buffer_.size());
    pos_ = 0;
    if (len_ == 0) {
      eof_ = true;
      return -1;
    }
  }
  return static_cast<unsigned char>(buffer_.at(pos_));
}

int JsonReader::get() {
  const int c = peek();
  if (c < 0) {
    return c;
  }
  ++pos_;
  ++offset_;
  if (c == '\n') {
    ++line_;
    column_ = 1;
  } else {
    ++column_;
  }
  return c;
}

void JsonReader::skip_whitespace() {
  for (int c = peek(); c == ' ' || c == '\t' || c == '\n' || c == '\r'; c = peek()) {
    get();
  }
}

void JsonReader::append_token(char c) {
  if (skipping_) {
    return;
  }
  if (token_.size() >= options_.max_token_bytes) {
    fail("max_token_bytes", "max_token_bytes exceeded");
  }
  token_.push_back(c);
}

Event JsonReader::next() {
  token_.clear();
  const Event event = advance();
  last_ = event;
  return event;
}

Event JsonReader::close(Event event) {
  get();
  path_.resize(frames_.back().base);
  frames_.pop_back();
  return event;
}

void JsonReader::set_key_segment(const Frame& frame) {
  path_.resize(frame.base);
  path_ += '/';
  for (const char c : token_) {
    if (c == '~') {
      path_ += "~0";
    } else if (c == '/') {
      path_ += "~1";
    } else {
      path_ += c;
    }
  }
}

void JsonReader::set_index_segment(Frame& frame) {
  path_.resize(frame.base);
  path_ += '/';
  path_ += std::to_string(frame.index);
  ++frame.index;
}

Event JsonReader::advance() {
  skip_whitespace();
  int c = peek();
  if (frames_.empty()) {
    if (!started_) {
      started_ = true;
      return parse_value(c);
    }
    if (c >= 0) {
      fail("syntax", "unexpected data after the top-level value");
    }
    return Event::end;
  }
  Frame& frame = frames_.back();
  if (!frame.object) {
    if (frame.state == 1) {
      if (c == ']') {
        return close(Event::array_end);
      }
      if (c != ',') {
        fail("syntax", "expected ',' or ']'");
      }
      get();
      skip_whitespace();
      c = peek();
    } else if (c == ']') {
      return close(Event::array_end);
    }
    frame.state = 1;
    set_index_segment(frame);
    return parse_value(c);
  }
  if (frame.state == 1) {
    if (c != ':') {
      fail("syntax", "expected ':'");
    }
    get();
    skip_whitespace();
    frame.state = 2;
    return parse_value(peek());
  }
  if (frame.state == 2) {
    if (c == '}') {
      return close(Event::object_end);
    }
    if (c != ',') {
      fail("syntax", "expected ',' or '}'");
    }
    get();
    skip_whitespace();
    c = peek();
  } else if (c == '}') {
    return close(Event::object_end);
  }
  if (c != '"') {
    fail("syntax", "expected a string key");
  }
  get();
  read_string();
  frame.state = 1;
  set_key_segment(frame);
  return Event::key;
}

Event JsonReader::parse_value(int c) {
  switch (c) {
    case -1:
      fail("syntax", "unexpected end of input");
    case '{':
    case '[': {
      if (frames_.size() >= options_.max_depth) {
        fail("max_depth", "max_depth exceeded");
      }
      get();
      frames_.push_back(Frame{.object = c == '{', .state = 0, .index = 0, .base = path_.size()});
      return c == '{' ? Event::object_begin : Event::array_begin;
    }
    case '"':
      get();
      read_string();
      return Event::string;
    case 't':
      read_literal("true");
      return Event::boolean;
    case 'f':
      read_literal("false");
      return Event::boolean;
    case 'n':
      read_literal("null");
      return Event::null;
    default:
      break;
  }
  if (c == '-' || is_digit(c)) {
    read_number();
    return Event::number;
  }
  fail("syntax", "unexpected character");
}

void JsonReader::read_literal(std::string_view word) {
  for (const char expected : word) {
    if (peek() != expected) {
      fail("syntax", "invalid literal");
    }
    get();
  }
  token_.assign(word);
}

void JsonReader::read_number() {
  const auto take = [this] { append_token(static_cast<char>(get())); };
  const auto digits = [this, &take] {
    if (!is_digit(peek())) {
      fail("syntax", "digit expected");
    }
    while (is_digit(peek())) {
      take();
    }
  };
  if (peek() == '-') {
    take();
  }
  const int first = peek();
  if (first == '0') {
    take();
    if (is_digit(peek())) {
      fail("syntax", "leading zeros are not allowed");
    }
  } else {
    digits();
  }
  if (peek() == '.') {
    take();
    digits();
  }
  if (peek() == 'e' || peek() == 'E') {
    take();
    if (peek() == '+' || peek() == '-') {
      take();
    }
    digits();
  }
}

void JsonReader::read_string() {
  for (;;) {
    const int c = get();
    if (c < 0) {
      fail("syntax", "unterminated string");
    }
    if (c == '"') {
      return;
    }
    if (c < 0x20) {
      fail("syntax", "control character in string");
    }
    if (c == '\\') {
      read_escape();
    } else if (c < 0x80) {
      append_token(static_cast<char>(c));
    } else {
      read_utf8(c);
    }
  }
}

void JsonReader::read_utf8(int lead) {
  int extra = 0;
  int low = 0x80;
  int high = 0xBF;
  if (lead >= 0xC2 && lead <= 0xDF) {
    extra = 1;
  } else if (lead >= 0xE0 && lead <= 0xEF) {
    extra = 2;
    if (lead == 0xE0) {
      low = 0xA0;
    } else if (lead == 0xED) {
      high = 0x9F;
    }
  } else if (lead >= 0xF0 && lead <= 0xF4) {
    extra = 3;
    if (lead == 0xF0) {
      low = 0x90;
    } else if (lead == 0xF4) {
      high = 0x8F;
    }
  } else {
    fail("invalid_utf8", "invalid UTF-8 lead byte");
  }
  append_token(static_cast<char>(lead));
  for (int i = 0; i < extra; ++i) {
    const int c = peek();
    if (c < low || c > high) {
      fail("invalid_utf8", "invalid UTF-8 sequence");
    }
    get();
    append_token(static_cast<char>(c));
    low = 0x80;
    high = 0xBF;
  }
}

std::uint32_t JsonReader::read_hex4() {
  std::uint32_t value = 0;
  for (int i = 0; i < 4; ++i) {
    const int digit = hex_value(get());
    if (digit < 0) {
      fail("invalid_escape", "invalid \\u escape");
    }
    value = (value << 4U) | static_cast<std::uint32_t>(digit);
  }
  return value;
}

void JsonReader::read_unicode_escape() {
  std::uint32_t cp = read_hex4();
  if (cp >= 0xDC00 && cp <= 0xDFFF) {
    fail("lone_surrogate", "unpaired low surrogate");
  }
  if (cp >= 0xD800 && cp <= 0xDBFF) {
    if (peek() != '\\') {
      fail("lone_surrogate", "unpaired high surrogate");
    }
    get();
    if (peek() != 'u') {
      fail("lone_surrogate", "unpaired high surrogate");
    }
    get();
    const std::uint32_t low = read_hex4();
    if (low < 0xDC00 || low > 0xDFFF) {
      fail("lone_surrogate", "unpaired high surrogate");
    }
    cp = 0x10000U + ((cp - 0xD800U) << 10U) + (low - 0xDC00U);
  }
  append_utf8(cp);
}

void JsonReader::append_utf8(std::uint32_t cp) {
  const auto tail = [this, cp](std::uint32_t shift) {
    append_token(static_cast<char>(0x80U | ((cp >> shift) & 0x3FU)));
  };
  if (cp < 0x80U) {
    append_token(static_cast<char>(cp));
  } else if (cp < 0x800U) {
    append_token(static_cast<char>(0xC0U | (cp >> 6U)));
    tail(0U);
  } else if (cp < 0x10000U) {
    append_token(static_cast<char>(0xE0U | (cp >> 12U)));
    tail(6U);
    tail(0U);
  } else {
    append_token(static_cast<char>(0xF0U | (cp >> 18U)));
    tail(12U);
    tail(6U);
    tail(0U);
  }
}

void JsonReader::read_escape() {
  const int c = get();
  switch (c) {
    case '"':
    case '\\':
    case '/':
      append_token(static_cast<char>(c));
      break;
    case 'b':
      append_token('\b');
      break;
    case 'f':
      append_token('\f');
      break;
    case 'n':
      append_token('\n');
      break;
    case 'r':
      append_token('\r');
      break;
    case 't':
      append_token('\t');
      break;
    case 'u':
      read_unicode_escape();
      break;
    default:
      fail("invalid_escape", "invalid escape sequence");
  }
}

void JsonReader::require_number() const {
  if (!last_ || *last_ != Event::number) {
    fail("usage", "the current event is not a number");
  }
}

std::optional<std::int64_t> JsonReader::as_int64() const {
  require_number();
  std::int64_t value = 0;
  const char* end = std::to_address(token_.end());
  const auto result = std::from_chars(token_.data(), end, value);
  if (result.ec != std::errc{} || result.ptr != end) {
    return std::nullopt;
  }
  return value;
}

std::optional<double> JsonReader::as_double() const {
  require_number();
  double value = 0;
  const char* end = std::to_address(token_.end());
  const auto result = std::from_chars(token_.data(), end, value);
  if (result.ec == std::errc::result_out_of_range && token_.find_first_of("eE") != std::string::npos &&
      token_.find_first_of('-', token_.find_first_of("eE")) != std::string::npos) {
    // Underflow: the value is too close to zero to represent; it becomes zero.
    return token_.front() == '-' ? -0.0 : 0.0;
  }
  if (result.ec != std::errc{} || result.ptr != end) {
    return std::nullopt;
  }
  return value;
}

void JsonReader::skip_value() {
  skipping_ = true;
  try {
    skip_inner();
  } catch (...) {
    skipping_ = false;
    throw;
  }
  skipping_ = false;
}

void JsonReader::skip_inner() {
  if (!last_) {
    fail("usage", "there is no current value to skip");
  }
  Event event = *last_;
  if (event == Event::key) {
    event = next();
  }
  if (event == Event::object_end || event == Event::array_end || event == Event::end) {
    fail("usage", "there is no current value to skip");
  }
  if (event != Event::object_begin && event != Event::array_begin) {
    return;
  }
  std::size_t depth = 1;
  while (depth > 0) {
    event = next();
    if (event == Event::object_begin || event == Event::array_begin) {
      ++depth;
    } else if (event == Event::object_end || event == Event::array_end) {
      --depth;
    }
  }
}

}  // namespace trysac::json_pull_parser
