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
- `constant_memory_test.cpp`: test `constant_memory`. It replaces the global `operator new` to count allocations, then reads arrays of 1,000 and 1,000,000 numbers and checks that the event counts are correct and that the larger read allocates no more bytes and no more calls than the smaller one.
- `json_reader_conformance_test.cpp`: test tagged `[conformance]`. It reads the JSONTestSuite `test_parsing` folder named by the environment variable `JSONTESTSUITE_DIR`. Files `y_*` must be accepted and `n_*` refused. The choice for each `i_*` file in a table in the test is checked; files not in the table are only required not to crash. The test calls `SKIP` when the variable is not set.
- `support.hpp`: shared helpers (a split source, event collection, `accepts`, `error_of`).

## Conformance tier

The `[conformance]` test needs the external suite. `ci/conformance-setup.sh` downloads a pinned release, checks its SHA-256 before unpacking and exports the folder. Without it the test is skipped. The local run is not expected to include it.

## Layout

Fixtures, if any, go in `tests/fixtures/`. Tests open them relative to the repository root.
