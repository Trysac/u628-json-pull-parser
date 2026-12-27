# Byte-level pull parser over a chunked source

Status: accepted (generated, pending human review)

## Context

Large JSON documents must be read with constant memory, in chunks of any size, without callbacks or a tree, and the events must not depend on how the input is divided.

## Decision

JsonReader pulls bytes from an abstract Source through a fixed buffer and runs an explicit-stack grammar byte by byte. Only the current token and the JSON Pointer path are stored, bounded by max_token_bytes and max_depth. Errors are one ParseError class with a stable code and a position.

## Consequences

Chunk independence follows from the design and needs no resumable state machine. Memory is constant for the number of values. Byte-level reading is slower than a SIMD or block scanner. The path string can reach depth times token limit in the worst case. Numbers are kept as raw text, so precision is the caller's choice.
