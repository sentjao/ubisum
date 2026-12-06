#!/usr/bin/env bash
# A major transition through backend/kernel/Directory.Build.targets (Kernel spec 1.3; code review 1, comment 4), on a
# probe package in a temporary folder with a local feed:
#   1.0.0 published -> 2.0.0 without a member fails (CP0002) -> its breaks generated into CompatibilitySuppressions.xml
#   -> 2.0.0 passes and is published -> 2.0.1 fails while the now unnecessary file stays -> passes once it is deleted.
# NB.GV is replaced by a stub GetBuildVersion that gives the targets the version's major.minor.
# Run in CI; by hand: bash backend/build/kernel-major.tests.sh
set -uo pipefail

# Paths written into the probe's files are the native ones (Git Bash on Windows: C:/...).
native() { if command -v cygpath >/dev/null; then cygpath -m "$1"; else echo "$1"; fi; }
targets=$(native "$(cd "$(dirname "$0")/../kernel" && pwd)/Directory.Build.targets")
work=$(native "$(mktemp -d)")
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/probe" "$work/feed" "$work/packages"
failures=0

cat >"$work/nuget.config" <<EOF
<configuration>
  <packageSources><clear /><add key="local" value="$work/feed" /></packageSources>
</configuration>
EOF

# probe <version> <with Foo: yes|no>
probe() {
  cat >"$work/probe/Ubisum.Probe.Major.csproj" <<EOF
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <TargetFramework>net10.0</TargetFramework>
    <Version>$1</Version>
    <!-- As NB.GV writes it (Kernel spec 1.5): major.minor.0.0, equal across a minor's patches. -->
    <AssemblyVersion>\$([System.Version]::Parse('\$(Version)').ToString(2)).0.0</AssemblyVersion>
    <RestorePackagesPath>$work/packages</RestorePackagesPath>
  </PropertyGroup>
  <Target Name="GetBuildVersion">
    <PropertyGroup>
      <MajorMinorVersion>\$([System.Version]::Parse('\$(Version)').ToString(2))</MajorMinorVersion>
    </PropertyGroup>
  </Target>
  <Import Project="$targets" />
</Project>
EOF
  if [ "$2" = yes ]; then
    echo 'namespace Probe; public class P { public void Foo() { } public void Bar() { } }' >"$work/probe/P.cs"
  else
    echo 'namespace Probe; public class P { public void Bar() { } }' >"$work/probe/P.cs"
  fi
}

# pack <baseline or empty> [extra arguments]; the output in $work/pack.log
pack() {
  local baseline=$1
  shift
  rm -rf "$work/probe/bin" "$work/probe/obj" "$work/out"
  dotnet pack "$work/probe" --configfile "$work/nuget.config" -o "$work/out" -nologo \
    -p:KernelBaselineVersion="$baseline" "$@" >"$work/pack.log" 2>&1
}

publish() { cp "$work"/out/*.nupkg "$work/feed/"; }

# expect <name> <0: success, 1: failure> [text the log must contain]
expect() {
  local name=$1 code=$2 text=${3:-} actual=$4
  if [ "$actual" -ne "$code" ] || { [ -n "$text" ] && ! grep -qF -- "$text" "$work/pack.log"; }; then
    echo "FAILED: $name - expected code $code${text:+ with '$text'}, got $actual:"
    tail -n 20 "$work/pack.log"
    failures=$((failures + 1))
  else
    echo "ok: $name"
  fi
}

probe 1.0.0 yes
pack ""; expect "1.0.0, a first release" 0 "" $?
publish

probe 2.0.0 no
pack 1.0.0; expect "2.0.0 without Foo fails until its breaks are listed" 1 "error CP0002" $?

pack 1.0.0 -p:ApiCompatGenerateSuppressionFile=true
expect "the breaks generated into CompatibilitySuppressions.xml" 0 "" $?
if ! grep -q "CP0002" "$work/probe/CompatibilitySuppressions.xml" 2>/dev/null \
  || ! grep -q "Probe.P.Foo" "$work/probe/CompatibilitySuppressions.xml"; then
  echo "FAILED: the file does not list CP0002 for Probe.P.Foo"
  failures=$((failures + 1))
else
  echo "ok: the file lists CP0002 for Probe.P.Foo"
fi

pack 1.0.0; expect "2.0.0 with the file passes" 0 "" $?
publish

probe 2.0.1 no
pack 2.0.0; expect "2.0.1 fails while the unnecessary file stays" 1 "error : Unnecessary suppressions found" $?

rm "$work/probe/CompatibilitySuppressions.xml"
pack 2.0.0; expect "2.0.1 passes once the file is deleted" 0 "strict mode 'true'" $?

if [ $failures -ne 0 ]; then
  echo "$failures test(s) failed"
  exit 1
fi
echo "All tests passed."
