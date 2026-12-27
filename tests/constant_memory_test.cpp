#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdlib>
#include <new>

#include "trysac/json_pull_parser/json_reader.hpp"

namespace {

std::atomic<std::size_t> g_bytes{0};
std::atomic<std::size_t> g_calls{0};

}  // namespace

// NOLINTBEGIN
void* operator new(std::size_t size) {
  g_bytes += size;
  ++g_calls;
  if (void* pointer = std::malloc(size == 0 ? 1 : size)) {
    return pointer;
  }
  throw std::bad_alloc();
}

void operator delete(void* pointer) noexcept { std::free(pointer); }

void operator delete(void* pointer, std::size_t /*size*/) noexcept { std::free(pointer); }
// NOLINTEND

namespace {

using trysac::json_pull_parser::Event;
using trysac::json_pull_parser::JsonReader;
using trysac::json_pull_parser::Source;

// Produces `[1,1,...,1]` with `count` numbers without storing the text.
class NumberArraySource : public Source {
 public:
  explicit NumberArraySource(std::size_t count) : last_(2 * count) {}
  std::size_t read(char* buffer, std::size_t capacity) override {
    std::size_t n = 0;
    while (n < capacity && pos_ <= last_) {
      buffer[n++] = byte(pos_++);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return n;
  }

 private:
  [[nodiscard]] char byte(std::size_t k) const {
    if (k == 0) {
      return '[';
    }
    if (k == last_) {
      return ']';
    }
    return (k % 2 == 1) ? '1' : ',';
  }
  std::size_t last_;
  std::size_t pos_ = 0;
};

struct Usage {
  std::size_t bytes;
  std::size_t calls;
  std::size_t events;
};

Usage measure(std::size_t count) {
  NumberArraySource source(count);
  const std::size_t bytes_before = g_bytes.load();
  const std::size_t calls_before = g_calls.load();
  std::size_t events = 0;
  {
    JsonReader reader(source);
    while (reader.next() != Event::end) {
      ++events;
    }
  }
  return Usage{.bytes = g_bytes.load() - bytes_before, .calls = g_calls.load() - calls_before, .events = events};
}

}  // namespace

TEST_CASE("constant_memory", "[memory]") {
  static_cast<void>(measure(10));
  const Usage small = measure(1000);
  const Usage big = measure(1000000);
  CHECK(small.events == 1002);
  CHECK(big.events == 1000002);
  CHECK(big.bytes <= small.bytes);
  CHECK(big.calls <= small.calls);
}
