# Project record

## Objective

Provide a pull parser for JSON that reads input in chunks of any size, returns one event at a time, and never builds the document in memory.

## Scope

- In scope: the public API of `JsonReader`, `Event`, `ReaderOptions`, `ParseError`, `Source`, `StringSource` and `StreamSource`, as described in [README.md](../README.md), with tests for each documented behaviour.
- In scope: conformance testing against the JSONTestSuite, run in CI when the suite is available.
- Out of scope: writing JSON, building trees, JSON Lines and comments.

## Timeline

| Date | Event                                                 |
| ---- | ----------------------------------------------------- |
| 2026 | Repository created from the factory utility template. |

## Effort metrics

Measured values only; a value that has not been measured stays "pending measurement".

| Metric                  | Value               |
| ----------------------- | ------------------- |
| Tokens (input / output) | 378499 / 79742      |
| Hours (human)           | pending measurement |
| Cost (USD)              | 0.6115              |
