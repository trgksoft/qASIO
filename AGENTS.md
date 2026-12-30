# AGENTS.md

Guidance for AI agents working in this repository.

## Working with the user

- Keep code, comments and commit messages in English.
- A question is not a request to edit. For "why", "is this right?" or "how
  should we do this?", answer from the code or logs and leave the files alone.
- Recheck the current files before answering a follow-up. The user edits and
  commits alongside you.
- For reviews, lead with concrete problems and their impact, and separate bugs
  from preferences. If nothing blocks the change, say so.
- The user often pastes audits from other models. Check each claim against the
  actual call sites and say which ones hold. Label hypothetical issues as such.
- Before a sizable feature or optimization, say what it gains (e.g. how many
  ms) and what it costs.
- Report what you tested, and distinguish automated checks from manual ones.

## Code

- C++17, UTF-8, Windows and MSVC only. Vendored code lives in `Source/lib/`;
  don't edit it.
- Choose the simplest design that works. Don't add subscriptions, stores,
  extra parameters or members, or a new class for something a plain function
  or an existing class can do.
- Each class should have one clear role, and its name should say what it does.
  Name expensive functions `compute...`, not `get...`.
- Keep headers light: put nontrivial implementations in a `.cpp`.
- `Source/utils/` is only for code that could be dropped into an unrelated
  program. App-specific helpers belong with the feature that uses them.
- Comment the non-obvious *why*, such as what a lock protects. Don't state
  unconfirmed causes as fact.
- Don't add validation or limits for problems no host has shown. If a backend
  accepts a format or buffer size, let it through.

## Audio and logging

- Keep slow work off the audio threads and outside the buffer lock: logging,
  statistics, UI updates.
- Diagnose from evidence. Read the logs first, and add logging if they don't
  answer the question. Copy a log before a new run can rotate it away.
- `debug` is for information that helps with user-level troubleshooting.
  `trace` is for detail only a developer or an AI would read. Include the
  device ID in per-device messages.
- Let spdlog filter by level. Guard a log call only when computing its
  arguments is expensive.
- Tracy is enabled in Debug and RelWithDebInfo, and off in Release and
  MinSizeRel. Don't link TracyClient into `qASIOSettings`.

## UI and docs

- UI strings exist in Korean, English and Japanese; update all three. Write
  natural Korean and English, not translated-sounding text.
- Keep notices non-intrusive: an inline callout, not a modal.
- `README.md` (Korean) and `README.en.md` should stay in sync.
- Use the `DialogLayout` scope DSL, with indentation showing the UI hierarchy.
  For a group built in place, use `row(options, fn)` or `column(options, fn)`.
- Keep a `DialogLayout::Node` when a group is populated later. For example,
  `AboutDialog` reserves `_updateRow = s.row()` and `addUpdateNotice` reopens
  it with `layout.scope(row, fn)`.

## Build and test

- `build/` belongs to the user's VS Code. Each agent uses its own directory,
  `build-<agent>/`: `build-claude/`, `build-codex/`, `build-opencode/`.
- Set `CMAKE_BUILD_TYPE` even with multi-config generators. Runtime outputs go
  under `Build-<TYPE>/` in the repository root, shared by all build directories.
- `BuildAll` builds the driver. `Configurator` is x86-only.
- `test_main` runs the Catch2 suite. `test_prefgui` drives the real settings
  window with a temporary settings file.
- Run the whole `test_main` suite after UI or layout changes. For a new layout
  helper, test the resulting control positions, including controls added later
  through a returned node.

## Commits

- Work on `develop` or a feature branch; direct commits to `master` are not
  allowed.
- Conventional Commits with a lowercase imperative description: `feat:`,
  `fix:`, `refactor:`, `perf:`, `docs:`, `test:`, `build:`, `ci:`, `chore:`,
  `ui:`. Add a short body only when the subject isn't enough.
- Keep commits small, one concern each; check recent history for the usual
  size. Put a preparatory refactor before the change that needs it.
- When asked to amend, put each fix in the commit that introduced the code, not
  just the latest one.
- Leave out unrelated changes, including the user's temporary edits.
- Preserve existing co-author trailers and add your own exactly once.
