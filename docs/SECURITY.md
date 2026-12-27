# Security notes

## Threat model

`json-pull-parser` is a library with no network access. Its only I/O is reading from a `Source`; `StreamSource` reads from a `std::istream` supplied by the caller. Input is treated as untrusted.

### Defended

- Malformed input: syntax errors stop the reader with a `ParseError` that gives the code, byte offset, line and column.
- Deep nesting: `max_depth` (default 512) caps the frame stack; exceeding it raises code `max_depth`.
- Large tokens: `max_token_bytes` (default 1 MiB) caps each key, string and number; exceeding it raises code `max_token_bytes`.
- Invalid text: invalid UTF-8, overlong forms, encoded surrogates, values above U+10FFFF, lone surrogate escapes, invalid escapes and raw control characters in strings are rejected.
- Memory use does not grow with the document size: only the current token, the path and the frame stack are stored, and the last two are bounded by the limits above.
- Skipped content (`skip_value`) is still syntax-checked.
- A bad input stream raises an `io` error instead of returning truncated data.

### Not defended

- Total input size and the number of events are not limited. Work is linear in the input, and no timeout is applied.
- `max_token_bytes` applies to each token separately. The path can hold up to `max_depth` keys, each up to `max_token_bytes` bytes, and escaping in a path can double a key's size. The total is not capped.
- Duplicate keys are not detected, and values are not interpreted beyond the typed accessors.
- A `Source` that blocks or throws is not guarded; its exceptions propagate to the caller.
- Allocation failure is not handled by the library and surfaces as `std::bad_alloc`.
- The library does not authenticate input, handle secrets, or sanitise data for other consumers.

## Dependencies and publishing

The library uses the standard library only. The package is not published; no registry upload is made from the repository.
