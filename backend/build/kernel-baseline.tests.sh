#!/usr/bin/env bash
# The tests of kernel-baseline.sh on fixed answers of `dotnet package search --format json` (code review 1, comment 1).
# Run in CI before the baseline is read; by hand: bash backend/build/kernel-baseline.tests.sh
set -uo pipefail

script="$(dirname "$0")/kernel-baseline.sh"
failures=0

found='{"version":2,"problems":[],"searchResult":[{"sourceName":"github","packages":[
  {"id":"P","version":"0.8.9"},{"id":"P","version":"0.8.10"},{"id":"P","version":"0.8.2"}]}]}'
empty='{"version":2,"problems":[],"searchResult":[{"sourceName":"github","packages":[]}]}'
unreachable='{"version":2,"problems":[],"searchResult":[{"sourceName":"github","packages":[],
  "problems":[{"text":"Unable to load the service index for source https://nuget.pkg.github.com/x/index.json.","problemType":"Error"}]}]}'
top_problem='{"version":2,"problems":[{"text":"Something failed.","problemType":"Error"}],"searchResult":[]}'
no_source='{"version":2,"problems":[],"searchResult":[]}'

# expect <name> <answer> <KernelFirstRelease> <expected output, or FAIL> [text the error must contain]
expect() {
  local name=$1 answer=$2 first=$3 expected=$4 message=${5:-}
  local output errors code
  errors=$(mktemp)
  output=$(bash "$script" P "$first" <<<"$answer" 2>"$errors")
  code=$?
  if [ "$expected" = FAIL ]; then
    if [ $code -eq 0 ] || ! grep -qF -- "$message" "$errors"; then
      echo "FAILED: $name - expected a failure with '$message', got code $code, output '$output', errors '$(cat "$errors")'"
      failures=$((failures + 1))
    else
      echo "ok: $name"
    fi
  elif [ $code -ne 0 ] || [ "$output" != "$expected" ]; then
    echo "FAILED: $name - expected '$expected', got code $code, output '$output', errors '$(cat "$errors")'"
    failures=$((failures + 1))
  else
    echo "ok: $name"
  fi
  rm -f "$errors"
}

expect "the latest version, sorted as versions" "$found" "" "0.8.10"
expect "a version while KernelFirstRelease is set" "$found" "true" FAIL "remove <KernelFirstRelease>"
expect "KernelFirstRelease in another case" "$found" "True" FAIL "remove <KernelFirstRelease>"
expect "a first release declared" "$empty" "true" ""
expect "no version, no declaration" "$empty" "" FAIL "does not declare <KernelFirstRelease>"
expect "no version, the declaration false" "$empty" "false" FAIL "does not declare <KernelFirstRelease>"
expect "an unreachable feed" "$unreachable" "" FAIL "Unable to load the service index"
expect "an unreachable feed at a first release" "$unreachable" "true" FAIL "Unable to load the service index"
expect "a problem at the top level" "$top_problem" "" FAIL "Something failed."
expect "no source answered" "$no_source" "true" FAIL "answered no source"

if [ $failures -ne 0 ]; then
  echo "$failures test(s) failed"
  exit 1
fi
echo "All tests passed."
