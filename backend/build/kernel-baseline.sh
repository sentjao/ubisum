#!/usr/bin/env bash
# The baseline of a Kernel package: the feed's latest version, against which Package Validation compares the new one
# (Kernel spec 1.3). Reads the answer of `dotnet package search <package> --exact-match --format json` on stdin and
# prints the version - or nothing at a first release. Fails rather than guess (code review 1, comment 1):
#   - any problem in the answer (an unreachable feed answers exit code 0, no packages and a problem);
#   - no version found while the package does not declare <KernelFirstRelease>true</KernelFirstRelease>;
#   - a version found while it still declares it (the first publish is done: the property goes).
# Usage: dotnet package search ... | bash kernel-baseline.sh <package> <KernelFirstRelease's value>
set -euo pipefail

package=$1
first_release=$(echo "${2:-}" | tr '[:upper:]' '[:lower:]')
answer=$(cat)

fail() {
  echo "::error::$package: $1" >&2
  exit 1
}

problems=$(jq -r '[.problems[]?, .searchResult[]?.problems[]?] | map(.text) | .[]' <<<"$answer")
if [ -n "$problems" ]; then
  fail "the feed search failed, so there is no baseline to trust: $problems"
fi

if [ "$(jq '.searchResult | length' <<<"$answer")" -eq 0 ]; then
  fail "the feed search answered no source"
fi

version=$(jq -r '[.searchResult[].packages[]?.version] | .[]' <<<"$answer" | sort -V | tail -n 1)

if [ -z "$version" ] && [ "$first_release" != "true" ]; then
  fail "the feed has no version, and the package does not declare <KernelFirstRelease>true</KernelFirstRelease>"
fi

if [ -n "$version" ] && [ "$first_release" = "true" ]; then
  fail "$version is in the feed: remove <KernelFirstRelease> from the package's .csproj"
fi

echo "$version"
