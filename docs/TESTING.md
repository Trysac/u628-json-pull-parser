# Testing

## Running

```sh
cmake -P scripts/check.cmake -- tests   # Catch2 tests
cmake -P scripts/check.cmake            # every gate
```

## Test files

All tests are in `tests/`, linked into one Catch2 executable.

- `json_reader_test.cpp`: unit tests of the public API. They cover the events of sample documents, event names with `to_string`, number accessors (`as_int64`, `as_double`, raw `text()`), string escapes and UTF-8 validation with error codes, invalid documents, error offset, line and column, `skip_value`, `max_depth` and `max_token_bytes` limits, JSON Pointer paths, and bad input streams.
- `json_reader_properties_test.cpp`: property tests. A generator builds random documents with known events and checks that the reader returns them for whole input, several chunk sizes and a split source. It also checks that every proper prefix of a generated container document is rejected and that `skip_value` consumes exactly one generated value.
- `constant_memory_test.cpp`: test `constant_memory`. It passes a counting `std::pmr::memory_resource` through `ReaderOptions::resource`, then reads arrays of 1,000 and 1,000,000 numbers and checks that the event counts are correct, that the reader makes allocations through the resource, and that the peak bytes in use for the larger read are no more than for the smaller one. It measures only allocations made through the reader's memory resource (its buffer, frame stack, token and path), not every allocation in the process. A second case checks that the counter grows with a long string token.
- `json_reader_conformance_test.cpp`: test tagged `[conformance]`. It reads the JSONTestSuite `test_parsing` folder at `build/conformance/json-test-suite/test_parsing`, relative to the repository root. Files `y_*` must be accepted and `n_*` refused. The choice for each `i_*` file in a table in the test is checked; files not in the table are only required not to crash. The test calls `SKIP` when the folder is missing.
- `support.hpp`: shared helpers (a split source, event collection, `accepts`, `error_of`).

## Conformance tier

The `[conformance]` test needs the external suite. `ci/conformance-setup.sh` downloads a pinned release, checks its SHA-256 before unpacking and exports the folder. Without it the test is skipped. The local run is not expected to include it.

## Layout

Fixtures, if any, go in `tests/fixtures/`. Tests open them relative to the repository root.
