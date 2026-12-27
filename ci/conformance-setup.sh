#!/usr/bin/env bash
# Downloads the pinned JSONTestSuite, verifies its SHA-256 and exports JSONTESTSUITE_DIR (CI only).
set -euo pipefail

commit="1ef36fa01286573e846ac449e8683f8833c5b26a"
sha256="32ab2fb37cc26679dbd9164dbb7053bcef10134643d53cb0cef45de7680dcdcc"
url="https://codeload.github.com/nst/JSONTestSuite/tar.gz/${commit}"
dest="${JSONTESTSUITE_WORKDIR:-${RUNNER_TEMP:-/tmp}/jsontestsuite}"

mkdir -p "${dest}"
archive="${dest}/suite.tar.gz"
curl --fail --silent --show-error --location "${url}" --output "${archive}"

if ! echo "${sha256}  ${archive}" | sha256sum --check --status; then
  echo "checksum mismatch for the JSONTestSuite archive" >&2
  exit 1
fi

tar -xzf "${archive}" -C "${dest}"
dir="${dest}/JSONTestSuite-${commit}/test_parsing"
if [ ! -d "${dir}" ]; then
  echo "test_parsing folder not found after unpacking" >&2
  exit 1
fi

echo "JSONTESTSUITE_DIR=${dir}"
if [ -n "${GITHUB_ENV:-}" ]; then
  echo "JSONTESTSUITE_DIR=${dir}" >> "${GITHUB_ENV}"
fi
