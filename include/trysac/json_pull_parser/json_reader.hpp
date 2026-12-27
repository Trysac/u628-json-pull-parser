/// @file
/// @brief Pull parser for JSON: one event at a time, any chunking, no document tree.
#pragma once

#include <cstddef>
#include <cstdint>
#include <istream>
#include <memory_resource>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

/// @brief The public API of this library.
namespace trysac::json_pull_parser {

/// @brief One step of the pull parser.
enum class Event : std::uint8_t {
  object_begin,  ///< A `{` was read.
  object_end,    ///< A `}` was read.
  array_begin,   ///< A `[` was read.
  array_end,     ///< A `]` was read.
  key,           ///< An object key was read; `text()` is the decoded key.
  string,        ///< A string value was read; `text()` is the decoded UTF-8.
  number,        ///< A number was read; `text()` is the raw number.
  boolean,       ///< `true` or `false` was read; `text()` is the literal.
  null,          ///< `null` was read.
  end,           ///< The document is complete and the input has no more data.
};

/// @brief Gives the stable name of an event.
/// @param event The event.
/// @return The name, such as `object_begin`, or `unknown` for a value outside the enumeration.
[[nodiscard]] std::string_view to_string(Event event) noexcept;

/// @brief Limits of a reader.
struct ReaderOptions {
  /// Maximum nesting of arrays and objects; deeper input fails with code `max_depth`.
  std::size_t max_depth = 512;
  /// Maximum bytes of one decoded string, key or number; larger fails with code `max_token_bytes`.
  std::size_t max_token_bytes = 1048576;
  /// Memory resource for every buffer the reader allocates. It must outlive the reader.
  std::pmr::memory_resource* resource = std::pmr::get_default_resource();
};

/// @brief The only error of this library. `code()` is stable and machine readable.
///
/// Codes: `syntax`, `invalid_utf8`, `invalid_escape`, `lone_surrogate`, `max_depth`, `max_token_bytes`, `io`, `usage`.
class ParseError : public std::runtime_error {
 public:
  /// @brief Creates the error.
  /// @param code Stable machine-readable code.
  /// @param message Short human-readable message without input data.
  /// @param offset Zero-based byte offset of the error.
  /// @param line One-based line of the error.
  /// @param column One-based column (in bytes) of the error.
  ParseError(std::string code, const std::string& message, std::size_t offset, std::size_t line, std::size_t column);
  /// @brief The stable error code.
  /// @return The code.
  [[nodiscard]] const std::string& code() const noexcept { return code_; }
  /// @brief The zero-based byte offset of the error.
  /// @return The offset.
  [[nodiscard]] std::size_t offset() const noexcept { return offset_; }
  /// @brief The one-based line of the error.
  /// @return The line.
  [[nodiscard]] std::size_t line() const noexcept { return line_; }
  /// @brief The one-based column of the error, counted in bytes.
  /// @return The column.
  [[nodiscard]] std::size_t column() const noexcept { return column_; }

 private:
  std::string code_;
  std::size_t offset_;
  std::size_t line_;
  std::size_t column_;
};

/// @brief A supplier of input bytes, read in chunks of any size.
class Source {
 public:
  /// @brief Creates the source.
  Source() = default;
  /// @brief Sources are not copyable.
  Source(const Source&) = delete;
  /// @brief Sources are not movable.
  Source(Source&&) = delete;
  /// @brief Sources are not movable.
  /// @return Never; deleted.
  Source& operator=(Source&&) = delete;
  /// @brief Sources are not copyable.
  /// @return Never; deleted.
  Source& operator=(const Source&) = delete;
  /// @brief Destroys the source.
  virtual ~Source() = default;
  /// @brief Reads the next bytes.
  /// @param buffer Where to write.
  /// @param capacity Maximum number of bytes to write.
  /// @return The number of bytes written; 0 means the end of the input.
  virtual std::size_t read(char* buffer, std::size_t capacity) = 0;
};

/// @brief A source over text in memory, optionally delivered in small chunks.
class StringSource : public Source {
 public:
  /// @brief Creates the source. The text must outlive the source.
  /// @param data The text.
  /// @param max_chunk Maximum bytes returned by one read (at least 1).
  explicit StringSource(std::string_view data, std::size_t max_chunk = static_cast<std::size_t>(-1));
  /// @brief Reads the next bytes.
  /// @param buffer Where to write.
  /// @param capacity Maximum number of bytes to write.
  /// @return The number of bytes written; 0 at the end.
  std::size_t read(char* buffer, std::size_t capacity) override;

 private:
  std::string_view data_;
  std::size_t max_chunk_;
};

/// @brief A source over a standard input stream. The stream must outlive the source.
class StreamSource : public Source {
 public:
  /// @brief Creates the source.
  /// @param stream The stream to read.
  explicit StreamSource(std::istream& stream) : stream_(&stream) {}
  /// @brief Reads the next bytes.
  /// @param buffer Where to write.
  /// @param capacity Maximum number of bytes to write.
  /// @return The number of bytes written; 0 at the end.
  /// @throws ParseError with code `io` when the stream is in a bad state.
  std::size_t read(char* buffer, std::size_t capacity) override;

 private:
  std::istream* stream_;
};

/// @brief Reads JSON (RFC 8259) one event at a time from a source, keeping only the current token in memory.
///
/// After any error thrown by a member the reader must not be used again.
class JsonReader {
 public:
  /// @brief Creates a reader. The source must outlive the reader.
  /// @param source The input.
  /// @param options The limits.
  explicit JsonReader(Source& source, ReaderOptions options = {});

  /// @brief Reads the next event.
  /// @return The event; `Event::end` repeatedly once the document is complete.
  /// @throws ParseError on invalid input, invalid UTF-8, or when a limit is exceeded.
  Event next();

  /// @brief The text of the current event: decoded key or string, raw number, `true`/`false`/`null`; empty otherwise.
  /// @return A view valid until the next call of `next()` or `skip_value()`.
  [[nodiscard]] std::string_view text() const noexcept { return token_; }

  /// @brief The current number as a 64-bit integer.
  /// @return The value, or `std::nullopt` when it is not an integer or does not fit.
  /// @throws ParseError with code `usage` when the current event is not a number.
  [[nodiscard]] std::optional<std::int64_t> as_int64() const;

  /// @brief The current number as a double, using `std::from_chars`.
  /// @return The value, or `std::nullopt` when it is out of range.
  /// @throws ParseError with code `usage` when the current event is not a number.
  [[nodiscard]] std::optional<double> as_double() const;

  /// @brief Skips the current value with all its content, still checking its syntax.
  ///
  /// After a `key` event it skips the value of that key. On a scalar it does nothing. The current event
  /// afterwards is the last event of the skipped value.
  /// @throws ParseError on invalid input in the skipped value, or with code `usage` when there is no value.
  void skip_value();

  /// @brief The JSON Pointer (RFC 6901) of the current event, such as `/items/3/name`.
  /// @return The pointer; empty for the top-level value.
  [[nodiscard]] std::string path() const { return {path_.data(), path_.size()}; }

 private:
  struct Frame {
    bool object;
    unsigned state;
    std::size_t index;
    std::size_t base;
  };

  void skip_inner();
  Event advance();
  Event parse_value(int c);
  Event close(Event event);
  int peek();
  int get();
  void skip_whitespace();
  [[noreturn]] void fail(const char* code, const char* message) const;
  void append_token(char c);
  void read_string();
  void read_escape();
  void read_utf8(int lead);
  std::uint32_t read_hex4();
  void read_unicode_escape();
  void append_utf8(std::uint32_t cp);
  void read_number();
  void read_literal(std::string_view word);
  void set_key_segment(const Frame& frame);
  void set_index_segment(Frame& frame);
  void require_number() const;

  Source* source_;
  ReaderOptions options_;
  std::pmr::vector<char> buffer_;
  std::size_t pos_ = 0;
  std::size_t len_ = 0;
  bool eof_ = false;
  std::size_t offset_ = 0;
  std::size_t line_ = 1;
  std::size_t column_ = 1;
  std::pmr::vector<Frame> frames_;
  std::pmr::string token_;
  std::pmr::string path_;
  std::optional<Event> last_;
  bool started_ = false;
  bool skipping_ = false;
};

}  // namespace trysac::json_pull_parser
