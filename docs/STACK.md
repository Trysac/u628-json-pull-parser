# Stack

## Used

| Tool | Why |
|---|---|
| C++20 | Language standard; the code uses designated initializers and `std::to_address`. |
| Standard library only | The library has no third-party dependencies (`allowed_dependencies` is empty). |
| CMake | Build and install; the library is the target `trysac::json_pull_parser`. |
| Catch2 v3 | Test framework for the unit, property and memory tests. |

## Notes

The test executable links Catch2 and the library. No other tool is required to build the library.
