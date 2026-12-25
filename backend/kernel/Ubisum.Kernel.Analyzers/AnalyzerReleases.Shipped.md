; The diagnostics each release added, changed or removed - an ID is never reused (Kernel spec 7.4). Every merge to
; main publishes the package, so a PR writes its rules here directly, under the version.json's major.minor.
; https://github.com/dotnet/roslyn-analyzers/blob/main/src/Microsoft.CodeAnalysis.Analyzers/ReleaseTrackingAnalyzers.Help.md

## Release 0.1

### New Rules

Rule ID | Category | Severity | Notes
--------|----------|----------|-------
UBI0001 | Ubisum.Wire | Error | JSON only through WireJson (rule 6)
UBI0002 | Ubisum.Wire | Error | A ubi-* name only through UbiHeaders (rule 6)
UBI0003 | Ubisum.Wire | Error | A GUID's bytes only through GuidBytesExtensions (rule 6)
UBI0004 | Ubisum.Wire | Error | MessageId.FromStorage only in the Kernel (rule 6)

## Release 0.2

### New Rules

Rule ID | Category | Severity | Notes
--------|----------|----------|-------
UBI0005 | Ubisum.Logging | Error | A log line at Information or above only through [LoggerMessage] (8.1)

## Release 0.3

### New Rules

Rule ID | Category | Severity | Notes
--------|----------|----------|-------
UBI0006 | Ubisum.Logging | Error | A protobuf message in a log only through ForLog(), never turned into a string (6.10)
