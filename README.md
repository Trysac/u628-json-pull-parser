# json-pull-parser

A C++20 pull parser for JSON. Loading a 2 GB file into a tree only to read three fields wastes memory, and callback-based event parsers are hard to follow. json-pull-parser reads its input in chunks of any size, returns one event per call to `next()`, and never builds the document in memory. Reading three fields of a large file needs memory for the current token and the current path, not for the document.

## Install

The package is not published. Use it from the repository with CMake:

```cmake
add_subdirectory(u628-json-pull-parser)
target_link_libraries(my_app PRIVATE trysac::json_pull_parser)
```

## Usage

```cpp
#include <iostream>
#include <trysac/json_pull_parser/json_reader.hpp>
using namespace trysac::json_pull_parser;
int main() {
  StringSource source(R"({"a":[1,true]})");
  JsonReader reader(source);
  for (Event e = reader.next(); e != Event::end; e = reader.next()) std::cout << to_string(e) << ' ' << reader.path() << '\n';
}
```

## Public API

- `JsonReader(Source& source, ReaderOptions options = {})`: creates a reader over a source.
- `Event next()`: returns the next event: `object_begin`, `object_end`, `array_begin`, `array_end`, `key`, `string`, `number`, `boolean`, `null`, or `end`. After `end`, further calls keep returning `end`.
- `std::string_view text()`: the decoded text of a `key` or `string` event, or the raw text of a `number` event. For `boolean` and `null` it is `true`, `false` or `null`; otherwise it is empty.
- `std::optional<std::int64_t> as_int64() const`: the current number as a 64-bit integer, or `std::nullopt` when it does not fit or has a fraction or exponent.
- `std::optional<double> as_double() const`: the current number converted with `std::from_chars`, or `std::nullopt` when it overflows. A number that underflows becomes zero.
- `void skip_value()`: skips the value of the current `key`, or the current array or object, including its content. The skipped content is still checked for syntax errors.
- `std::string path() const`: the JSON Pointer of the current position, such as `/items/3/name`. `~` is written as `~0` and `/` as `~1`.
- `ReaderOptions`: `max_depth` (default 512) limits nesting of arrays and objects; `max_token_bytes` (default 1048576) limits the size of one key, string or number.
- `ParseError` (derived from `std::runtime_error`): `code()`, `offset()`, `line()` and `column()`. Codes: `syntax`, `usage` (an accessor used on a non-number event, or `skip_value()` with no current value), `io` (a bad input stream), `max_depth`, `max_token_bytes`, `invalid_utf8`, `invalid_escape`, `lone_surrogate`.
- `Source`: abstract base with `std::size_t read(char* buffer, std::size_t capacity)`; `StringSource(std::string_view data, std::size_t max_chunk)` and `StreamSource(std::istream& stream)` are provided.

## Limits and behaviour

- Input is read as UTF-8. Strings must not contain raw control characters; invalid UTF-8, overlong forms, encoded surrogates and values above U+10FFFF are rejected. Escapes are decoded to UTF-8, and a `\u` surrogate pair must be complete.
- Numbers follow the JSON grammar: no leading zeros, no leading `+`, no `NaN` or `Infinity`.
- A byte order mark and a NUL byte outside a string are syntax errors.
- Duplicate keys are reported as they appear; the reader does not check for them.
- Comments and trailing content after the top-level value are errors.

Not included: writing JSON, building trees, JSON Lines, and comments.

Security notes: [docs/SECURITY.md](docs/SECURITY.md).

## How to verify

```sh
cmake -P scripts/configure.cmake
cmake -P scripts/check.cmake
```

The JSONTestSuite conformance tests run only in CI:

```sh
bash ci/conformance-setup.sh
FABRICA_CI=1 cmake -P scripts/configure.cmake
FABRICA_CI=1 cmake -P scripts/check.cmake -- tests
```

Conformance status: the JSONTestSuite was not run for this README. Only the local tests, including the hand-written cases, were run.
