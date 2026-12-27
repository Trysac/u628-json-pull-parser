#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory_resource>
#include <span>
#include <string>

#include "trysac/json_pull_parser/json_reader.hpp"

namespace {

using trysac::json_pull_parser::Event;
using trysac::json_pull_parser::JsonReader;
using trysac::json_pull_parser::ReaderOptions;
using trysac::json_pull_parser::Source;
using trysac::json_pull_parser::StringSource;

// Forwards every allocation to the default resource and records the bytes in use and their peak.
class CountingResource final : public std::pmr::memory_resource {
 public:
  [[nodiscard]] std::size_t peak() const noexcept { return peak_; }
  [[nodiscard]] std::size_t allocations() const noexcept { return allocations_; }

 private:
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    void* block = upstream_->allocate(bytes, alignment);
    in_use_ += bytes;
    peak_ = std::max(peak_, in_use_);
    ++allocations_;
    return block;
  }
  void do_deallocate(void* block, std::size_t bytes, std::size_t alignment) override {
    in_use_ -= bytes;
    upstream_->deallocate(block, bytes, alignment);
  }
  [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }

  std::pmr::memory_resource* upstream_ = std::pmr::get_default_resource();
  std::size_t in_use_ = 0;
  std::size_t peak_ = 0;
  std::size_t allocations_ = 0;
};

// Produces `[1,1,...,1]` with `count` numbers without storing the text.
class NumberArraySource : public Source {
 public:
  explicit NumberArraySource(std::size_t count) : last_(2 * count) {}
  std::size_t read(char* buffer, std::size_t capacity) override {
    std::size_t n = 0;
    for (char& slot : std::span<char>(buffer, capacity)) {
      if (pos_ > last_) {
        break;
      }
      slot = byte(pos_++);
      ++n;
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
  std::size_t peak;
  std::size_t allocations;
  std::size_t events;
};

Usage measure(std::size_t count) {
  NumberArraySource source(count);
  CountingResource resource;
  std::size_t events = 0;
  {
    JsonReader reader(source, ReaderOptions{.resource = &resource});
    while (reader.next() != Event::end) {
      ++events;
    }
  }
  return Usage{.peak = resource.peak(), .allocations = resource.allocations(), .events = events};
}

}  // namespace

TEST_CASE("constant_memory", "[memory]") {
  const Usage small = measure(1000);
  const Usage big = measure(1000000);
  INFO("peak bytes for 1000 numbers: " << small.peak << ", for 1000000 numbers: " << big.peak);
  CHECK(small.events == 1002);
  CHECK(big.events == 1000002);
  // The counter must see the reader's own allocations, or the peak comparison below proves nothing.
  CHECK(small.allocations > 0);
  CHECK(big.peak <= small.peak);
}

TEST_CASE("constant_memory counter detects allocations that grow with the input", "[memory]") {
  const std::string text = "\"" + std::string(100000, 'a') + "\"";
  StringSource source(text);
  CountingResource resource;
  JsonReader reader(source, ReaderOptions{.resource = &resource});
  CHECK(reader.next() == Event::string);
  CHECK(resource.peak() >= 100000);
}
