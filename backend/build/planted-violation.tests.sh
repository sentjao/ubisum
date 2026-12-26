#!/usr/bin/env bash
# The Kernel's architecture rules reach the hosts and the Contracts (Kernel spec 7.4; code review 1's recommendation):
# in each folder of hosts/ and contracts/ that has a version list, a small project that breaks a rule on purpose is
# built as any project there - the folder's own Directory.Build.props, version list and nuget.config - and its build
# must fail with that rule's error. A new host is found by its version list: nothing to add here.
# Run in CI; by hand: bash backend/build/planted-violation.tests.sh
set -uo pipefail

cd "$(dirname "$0")/.."
log=$(mktemp)
probe=""
trap 'rm -rf "$log" ${probe:+"$probe"}' EXIT
failures=0

# plant <folder>: the project in $probe. A GUID's bytes in Microsoft's layout, not the wire's: UBI0003.
plant() {
  probe=$1/planted-violation
  mkdir "$probe" || exit 1
  cat >"$probe/Ubisum.PlantedViolation.csproj" <<'PROJECT'
<Project Sdk="Microsoft.NET.Sdk" />
PROJECT
  cat >"$probe/PlantedViolation.cs" <<'CODE'
namespace Ubisum.PlantedViolation;

public static class PlantedViolation
{
    public static byte[] Bytes(Guid id) =>
        id.ToByteArray();
}
CODE
}

uproot() {
  rm -rf "$probe"
  probe=""
}

# expect_refused <folder>
expect_refused() {
  if dotnet build "$probe" -nologo >"$log" 2>&1; then
    echo "FAILED: $1 - the planted violation builds: the analyzers do not check this folder"
    failures=$((failures + 1))
  elif ! grep -qF "error UBI0003" "$log"; then
    echo "FAILED: $1 - the build fails, but not with UBI0003:"
    tail -n 20 "$log"
    failures=$((failures + 1))
  else
    echo "ok: $1 - refused with UBI0003"
  fi
}

folders=$(find hosts contracts -name Directory.Packages.props -exec dirname {} \; | sort)
if [ -z "$folders" ]; then
  echo "FAILED: no version list found in hosts/ and contracts/"
  exit 1
fi

for folder in $folders; do
  plant "$folder"
  expect_refused "$folder"
  uproot
done

if [ $failures -ne 0 ]; then
  echo "$failures test(s) failed"
  exit 1
fi
echo "All tests passed."
