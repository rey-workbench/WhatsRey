#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
case "${OS:-}" in
    Windows_NT) WA_TEST_DATA_HOME=$(cd "$tmp" && pwd -W) ;;
    *) WA_TEST_DATA_HOME=$tmp ;;
esac
export WA_TEST_DATA_HOME
"$@"
