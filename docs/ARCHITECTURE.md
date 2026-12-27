# Architecture

`json-pull-parser` is one class, `JsonReader`, that reads bytes from an abstract `Source` and returns one `Event` per call to `next()`.

- The reader pulls bytes through a fixed 4 KiB buffer (`buffer_`), one byte at a time. Chunk boundaries are invisible to the grammar, so every division of the input gives the same events.
- The grammar is an explicit stack of frames (`frames_`), each holding the container type, a small state and the array index or path base. It does not use recursion. Depth is capped by `ReaderOptions::max_depth`.
- Only the current token (`token_`, capped by `max_token_bytes`) and the JSON Pointer of the current position (`path_`) are stored. Memory does not grow with the number of values in the document.
- Strings are validated as UTF-8 and escapes are decoded. A lone surrogate escape is an error.
- `ParseError` is the only error type thrown by the reader, apart from standard allocation failures. `code()` is a fixed string, and `offset()`, `line()` and `column()` locate the error.
- `skip_value()` reads events with the same code path and discards them, so skipped content is still checked.
- `StreamSource` wraps a `std::istream`; a bad stream raises an `io` error.

The path holds one escaped key or index for each open container, so its size is bounded by `max_depth` times the size limit of one token.
