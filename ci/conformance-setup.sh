#!/usr/bin/env bash
# Downloads the pinned JSONTestSuite, verifies its SHA-256 and unpacks test_parsing to
# build/conformance/json-test-suite/test_parsing. Run from the repository root; the conformance test reads that path.
set -euo pipefail

commit="1ef36fa01286573e846ac449e8683f8833c5b26a"
sha256="32ab2fb37cc26679dbd9164dbb7053bcef10134643d53cb0cef45de7680dcdcc"
url="https://codeload.github.com/nst/JSONTestSuite/tar.gz/${commit}"
dest="build/conformance/json-test-suite"

mkdir -p "${dest}"
archive="build/conformance/suite.tar.gz"
curl --fail --silent --show-error --location "${url}" --output "${archive}"

if ! echo "${sha256}  ${archive}" | sha256sum --check --status; then
  echo "checksum mismatch for the JSONTestSuite archive" >&2
  exit 1
fi

tar -xzf "${archive}" -C "${dest}" --strip-components=1
if [ ! -d "${dest}/test_parsing" ]; then
  echo "test_parsing folder not found after unpacking" >&2
  exit 1
fi

echo "test_parsing unpacked to ${dest}/test_parsing"
