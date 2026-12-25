# Ubisum backend — instructions for Claude Code

Start Claude Code in `C:\src\ubisum\backend`. This file holds the standing rules for backend sessions. It is short on
purpose. The session's state and its long rules live in the hand-off.

## At the start of every session
1. Read the hand-off `C:\Ubi\Current\claude-sync\NextSession-Prompt.md` in full. `NextSession-Context.md` beside it is
   the same state, shorter. Its "Rules for writing" (including the "Gone — do not use" lists), "Saving" and "Working
   with Shlomo" apply here. Its "How to start" and parts of "Saving" describe the claude.ai cloud workspace
   (`device_*` tools, `add_repo`, `/home/claude`, `~/ed.py`, the ASB emulator unavailable). Here you work on Shlomo's
   own PC, so use the local equivalents under "Working on this PC" below.
2. Look in `C:\src\ubisum\claude-sync\be\` for firmware files newer than the hand-off. If there are any, take them first.
3. Check each master's size against the hand-off (and its MD5 with `Get-FileHash -Algorithm MD5`) before the first
   edit. Another session (claude.ai, or another Claude Code) may have written in parallel.
4. `git fetch origin` and `git status`. Note any untracked files that are not ours and leave them alone.

## Working with Shlomo
- **Reply in Russian, informal "ты"**, even when he writes in English. Documents, code, comments and commit messages
  are in English.
- **One point per message**, even sub-points. Start from what is already decided and say what is new. Answer every
  "why" directly and fully. When he says "I don't understand", start again from the beginning: step by step, a table,
  an analogy from SQL Server / ADO.NET / EF Core / WCF.
- **Confirm acceptance of the whole point.** "OK", "let's proceed" or "good" may only mean "go on discussing". Ask
  before recording a decision. "Merge" / "merge please" means merge now. "принять" / "sure" after a stated risk means
  accepted.
- His messages are often **dictated**, and the recognition garbles words ("Valgrind" = Wolverine, "BrickU" = Requeue,
  "nougat" = NuGet, "Biceps" = Bicep). When you are unsure, confirm briefly.
- Senior .NET/C#. A SQL Server background, only a little PostgreSQL. No Orleans, TLS/PKI, Android or architecture-test
  background. He knows Roslyn.
- He reads code before running it. Give a reading order. For anything he runs himself, give exact PowerShell
  commands and the expected output, one step at a time.
- **End every reply with a short status (✅ / ⏳ / ➡️) and the standing reminders** listed at the end of the hand-off
  ("Working with Shlomo" → "End every reply …"). He asked to be reminded of everything, every time.

## Our documents
| Document | Where | Note |
|---|---|---|
| `KernelSpec.md` | `C:\Ubi\Current\BE` | the Kernel spec, draft 9 + edits; only decided, current text |
| `KernelSpec-DiscussionState.md` | `C:\Ubi\Current\BE` | **the master of every decision and of the spikes' results**; read its newest bullets |
| `BackendHLD.md`, `BackendHLD-DiscussionState.md` | `C:\Ubi\Current\BE` | the backend HLD, draft 6 in progress, and its decisions; `BackendHLD-draft5-frozen-2026-11-11.pdf` frozen |
| `kernel-review-N-{prompt,comments,decisions}.md`, `review-N-*.md` | `C:\Ubi\Current\BE` | ChatGPT review rounds (Kernel 1–8, HLD 1–3) and our decisions; the packs in `C:\src\ubisum\claude-sync\Review …` |
| `FirmwareChangesFromBackend.md` | `C:\Ubi\Current\BE` + `C:\src\ubisum\claude-sync\firmware-changes-from-backend.md` | what we asked of the firmware (BF-NN); keep both copies identical and compare them |
| Functional spec | `C:\Ubi\Current\Functional\Ubisum-FunctionalSpec-6.3-en.md` (+ `.pdf`); `functional-spec-open-items.md` | the product's behaviour; changes go to the open items |
| The device protocol | `C:\src\ubisum\contracts\device\ubisum\device\protocol\v1\protocol.proto`, samples in `contracts\device\samples` | the contract shared with the firmware |
| `tls-test` | `C:\Ubi\Current\BE\tls-test` | the live test endpoint `d-test.ubisum.net`; holds test keys and a pfx password — never read or print them unasked |
| The hand-off | `C:\Ubi\Current\claude-sync\NextSession-Prompt.md`, `NextSession-Context.md` | the session's state and the long rules |

## The firmware project
- The firmware is a separate project with its own sessions and chat. Shlomo is its author too. Its code is in this
  monorepo (`firmware/`), but **we never change `firmware/` or `android/`**, nor the firmware's documents. The
  firmware's specs as we read them: `C:\Ubi\Current\FW\` (`FirmwareHLD.pdf`, `ProtocolSpec.pdf`,
  `StateMachineSpec.pdf`, `StateMachineMatrix.pdf`, `EventLoopSpec.pdf`, `PlatformSpec.pdf`). Their working drafts and
  hand-offs (`hld-draft*.md`, `*-spec-draft*.md`, `NextSession-FW*.md`) are in `C:\src\ubisum\claude-sync`. Read them,
  never edit them.
- **We exchange only papers**, in `C:\src\ubisum\claude-sync\be\`. Ours are named `FirmwareSync-backend-{ask,reply,note}-<date>-<topic>.md`,
  theirs `FirmwareSync-{answers,questions,note}-<date>-<topic>.md`. Each of ours ends with a pasteable English message.
  Shlomo carries it to their chat. Before 22.11 the papers sat in `claude-sync` itself.
- A change we need from the firmware gets the next free **BF-NN** number (in the hand-off) and a row in
  `FirmwareChangesFromBackend.md`. Their items are numbered FW-NN.
- **Decisions Shlomo made in the firmware chat** are recorded as decided without a second review. Flag them only
  where they touch an earlier HLD decision.
- The protocol is a shared contract. Each side makes its own commit to `contracts/device/` (run
  `tools\.venv\Scripts\python tools\check.py` in `contracts\device` first). The firmware's half of BF-33/34/04 is in
  (`d0f5dd8`). Ours comes with the Gateway's code.

## Decisions and documents
- **Record each decision at once**, as the hand-off's "Saving" says. Kernel decisions go in a bullet in
  `KernelSpec-DiscussionState.md` just above `## Waiting for the author's OK`. Don't assume the bullet above it is
  ours. HLD decisions go in `BackendHLD-DiscussionState.md` with a `[d6]` mark, an Appendix B row and the status line.
- `KernelSpec.md` holds only decided, current text (no strikethrough). Its history goes in Appendix A's dated rows.
  Anything undecided is **[proposed]**. The HLD marks a change `~~old~~ [d6] (…) new`. The HLD stays general; the
  "how" goes to the specs.
- What needs no discussion (direct consequences, making text coherent) write at once, **flag it**, and list it to him
  afterwards.
- **Editing a master:** back it up first, outside his folders (the session's scratchpad or `%TEMP%`, never in
  `C:\Ubi` or `C:\src\ubisum`). Each replacement must match exactly once, which is what the Edit tool already
  requires. Keep files UTF-8 and LF. Compare the size before and after. Long new sections: write them as a separate
  scratch file, then splice them in.
- Diagrams in Mermaid. Render each changed diagram and look at it (`npx -y @mermaid-js/mermaid-cli`).
- **Check facts before stating them** about Wolverine, Marten, Npgsql, PostgreSQL, Orleans, Azure and the like. Read
  the library's code when its behaviour matters: `ilspycmd -p -o <dir> <dll>` on the NuGet package's DLL. Cite the
  source.
- Papers for the firmware go to `C:\src\ubisum\claude-sync\be\`, each with a pasteable English message for their
  chat. YouTrack project **BE** (next number in the hand-off): deferred and pilot items, marked in the summary.

## Code
- **HLD 3.1 principle 12:** small methods understood at a glance, named in the specs' language. Decisions are pure
  functions with unit tests (the infrastructure's too). A resource's acquire and release are seen together (`using` /
  `await using`, or `try`/`finally`). A method that keeps a resource says so in what it returns. This is the preferred
  style, not a commandment.
- **C# layout (the author, 25.12):** every private field is `_camelCase`, constants and `static readonly` too. An
  expression-bodied method ends its line with `=>`, and its body goes on the next line, even when all would fit in one.
  A chain of three calls or more is broken: the object, then each call on its own line. No chain in a loop's header: a
  variable before the loop, or `.ToList().ForEach(...)`. A line longer than about 100 characters is broken too, even
  with fewer calls (25.12).
- A static class only when it is pure (Kernel 1.7). Tests use xUnit.net v3, Moq and `FakeTimeProvider`. xUnit1051:
  pass `TestContext.Current.CancellationToken`.
- **Tests — his rules (22.12):** unit tests cover as much as possible. Integration tests check how the parts work
  together, not scenarios (a few scenarios may stay among them): add a check to a test whose host is already up before
  adding a new host. End-to-end tests are only a few sanity scenarios. Unit and integration tests run in CI/CD, as fast
  as possible; end-to-end tests run on a later step and are observed, and a merge never depends on them. He does not
  review tests: the stage's code review does.
- Packages go through `Directory.Packages.props` (1.7). Each project has a lock file (`packages.lock.json`); a new
  project's lock file is written by its first restore and committed. **Npgsql 9.0.4** until Marten, Weasel and
  Wolverine move to 11 (BE-13).
- Wolverine uses `TypeLoadMode.Static` in CI and production and `Dynamic` locally. The generated code is never in Git
  (`Internal/Generated/` is ignored). Run `dotnet run --no-build -- codegen write` **only inside the host project's
  folder**, then `-p:CodegenMode=Static`. Delete `Internal/Generated` before a dynamic build.
- **A chain's shape never depends on the environment or a host's settings** (a middleware added conditionally is
  silent in a static build).
- Check every `.csproj` / `.props` / `.slnx` as XML before committing (an XML comment containing `--` broke his build
  once).
- **The first architecture rule of each kind** (ArchUnitNET, an analyzer, reflection) is written with him, line by
  line (Kernel 7.4).
- Spike code under `backend/spike/` is closed. Production code goes elsewhere in `backend/`, planned with him first.

## Git and pull requests
- **One new branch per finished step**, from `origin/main` (`git fetch origin`, `git switch -c <branch> origin/main`).
  Small commits, then a **draft PR**. Keep the PR's checklist current. Record each finding at once in
  `KernelSpec-DiscussionState.md` and in the PR's checklist.
- PRs: use `gh` if `gh auth status` succeeds (repository `sentjao/ubisum`). Otherwise push and give him
  `https://github.com/sentjao/ubisum/compare/main...<branch>?expand=1`.
- CI must be green. **Merge only on his word in the chat**: mark ready, then merge with **rebase**
  (`gh pr ready <n>`, `gh pr merge <n> --rebase`). Spike PRs merge without review. All other code is reviewed by him
  in GitHub or Rider first.
- Never push to `main` directly. Never force-push a branch he has pulled. Never rewrite merged history.
- Minor findings are fixed in the next PR (his rule) and flagged.
- `claude-sync/`, secrets, `.env`, keys and `*-commit-msg.txt` never go into Git (the root `.gitignore`).
- Contract changes (`contracts/device/`): run `tools\.venv\Scripts\python tools\check.py` in `contracts\device`
  first. The firmware and we each make our own commit.

## Working on this PC
- Windows, PowerShell 5.1, Windows Terminal. The repository is `C:\src\ubisum` (a monorepo: `backend`, `contracts`,
  `firmware`, `android`). This session also reaches `C:\Ubi\Current`, `C:\src\ubisum\claude-sync`,
  `C:\src\ubisum\contracts` and `C:\src\ubisum\.github` through `permissions.additionalDirectories` in
  `.claude/settings.local.json` (personal, not in Git).
- **Docker Desktop must be running** for Testcontainers and the ASB emulator. Check with
  `docker info --format "{{.ServerVersion}}"`. If it is not running:
  `Start-Process "C:\Program Files\Docker\Docker\Docker Desktop.exe"`, then wait for "Engine running". The
  container `ubi-pg18` (PostgreSQL 18, `127.0.0.1:55432`) is for hand work only: `docker start ubi-pg18`.
- The ASB scenarios run here against the emulator (Testcontainers), or against a real namespace via `UBI_SPIKE_ASB`.
  Every Azure resource that costs money is created only on his word, in its own resource group, and deleted after use.
- **Azure:** he runs `az login` himself (MFA). Run Azure commands only on his word, one step at a time. The live test
  endpoint `d-test.ubisum.net` (resource group `ubisum-test`) stays up until the firmware's bench. Never delete it
  unasked.
- Never write temporary files into his folders. Use the session's scratchpad.

## At the end of a session (or a milestone)
Update the hand-off `C:\Ubi\Current\claude-sync\NextSession-Prompt.md` (and `NextSession-Context.md`): where we
are, what was decided, the masters' sizes and MD5, the next task. It replaces every earlier version. Tell him to copy
it into the claude.ai Project (`claude/next-session-prompt.md`) if the next session runs there.
