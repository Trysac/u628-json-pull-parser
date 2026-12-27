#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "support.hpp"

namespace fs = std::filesystem;

namespace {

// The choice for each i_* file of JSONTestSuite: true means this reader accepts it. Files not listed are only
// required not to crash.
std::map<std::string, bool> implementation_defined() {
  return {
      {"i_number_neg_int_huge_exp.json", true},
      {"i_number_pos_double_huge_exp.json", true},
      {"i_number_real_neg_overflow.json", true},
      {"i_number_real_pos_overflow.json", true},
      {"i_number_real_underflow.json", true},
      {"i_number_too_big_neg_int.json", true},
      {"i_number_too_big_pos_int.json", true},
      {"i_number_very_big_negative_int.json", true},
      {"i_string_1st_surrogate_but_2nd_missing.json", false},
      {"i_string_1st_valid_surrogate_2nd_invalid.json", false},
      {"i_string_incomplete_surrogate_and_escape_valid.json", false},
      {"i_string_incomplete_surrogate_pair.json", false},
      {"i_string_incomplete_surrogates_escape_valid.json", false},
      {"i_string_invalid_lonely_surrogate.json", false},
      {"i_string_invalid_surrogate.json", false},
      {"i_string_invalid_utf-8.json", false},
      {"i_string_inverted_surrogates_U+1D11E.json", false},
      {"i_string_iso_latin_1.json", false},
      {"i_string_lone_second_surrogate.json", false},
      {"i_string_lone_utf8_continuation_byte.json", false},
      {"i_string_not_in_unicode_range.json", false},
      {"i_string_overlong_sequence_2_bytes.json", false},
      {"i_string_overlong_sequence_6_bytes.json", false},
      {"i_string_overlong_sequence_6_bytes_null.json", false},
      {"i_string_truncated-utf-8.json", false},
      {"i_string_UTF-8_invalid_sequence.json", false},
      {"i_structure_500_nested_arrays.json", true},
      {"i_structure_UTF-8_BOM_empty_object.json", false},
  };
}

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

TEST_CASE("JSONTestSuite test_parsing", "[conformance]") {
  // Filled by ci/conformance-setup.sh; the tests run with the repository root as the working directory.
  const fs::path dir = "build/conformance/json-test-suite/test_parsing";
  const auto table = implementation_defined();
  if (!fs::is_directory(dir)) {
    SKIP("build/conformance/json-test-suite/test_parsing is missing; run ci/conformance-setup.sh first");
  }
  std::vector<fs::path> files;
  for (const auto& entry : fs::directory_iterator(dir)) {
    if (entry.path().extension() == ".json") {
      files.push_back(entry.path());
    }
  }
  REQUIRE(files.size() > 300);
  for (const fs::path& file : files) {
    const std::string name = file.filename().string();
    const bool accepted = jp_test::accepts(read_file(file));
    INFO(name);
    if (name.starts_with("y_")) {
      CHECK(accepted);
    } else if (name.starts_with("n_")) {
      CHECK_FALSE(accepted);
    } else if (name.starts_with("i_")) {
      const auto choice = table.find(name);
      if (choice != table.end()) {
        CHECK(accepted == choice->second);
      }
    }
  }
}
