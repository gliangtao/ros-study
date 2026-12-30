---
name: check_gaps
description: Audit a study day's plan.md against its notes.md and the actual workspace, showing each plan item's completion status, then propose filling the gaps one by one. Use when the user asks to check gaps, audit a study day, or invokes /check_gaps.
---

# check_gaps

Audit one study day: compare `study/<NN>-<topic>/plan.md` against `notes.md` **and the real workspace**, report each plan item's status, then walk the user through the remaining gaps one at a time.

The audit is evidence-based: a plan item counts as done only when something in the session, the notes, or the filesystem proves it. Notes are the user's own record — trust them for _intent and reflection_, but verify claims that are checkable (files exist, tests pass, tools installed).

## Procedure

### 1. Resolve the day

Map the user's argument to `study/<NN>-<topic>/`. If missing or ambiguous, list the folders and ask. If the day has no `notes.md` yet, say so — the audit becomes "everything pending," and suggest running `write_notes` first.

### 2. Read the inputs

- The day's `plan.md` (and `notes.md` if present).
- The PDF section for that day (`plan/ROS2_Study_Plan.pdf`, via the page map in the `write_plan` skill) **only if** plan.md looks incomplete or the user suspects transcription drift. plan.md is a transcription of the PDF; if it matches the established format, trust it.

### 3. Decompose the plan into checkable items

One row per plan field, splitting compound items:

| Source field             | Typical rows                                                                         |
| ------------------------ | ------------------------------------------------------------------------------------ |
| `Study:`                 | each named topic (often covered inside Theory/notes)                                 |
| `Theory:`                | each semicolon-separated claim                                                       |
| `Build:`                 | each semicolon-separated task ("install stack", "create N packages", "establish CI") |
| `Code:`                  | the coding task; check the artifact exists and tests pass                            |
| `Scenario:`              | the scenario question — answered in notes?                                           |
| `Done when:`             | the day's gate — always its own row, usually the hardest                             |
| `Read:`                  | each link — opened? (unknowable from disk; ask or mark unknown)                      |
| `Check after answering:` | each listed check — run? passed?                                                     |
| Day-specific blocks      | lab command blocks, interview questions, concept tables the PDF attaches to the day  |

### 4. Verify against reality

For each item that can be checked on disk or by running something, actually check it — don't take the notes' word for checkable things:

- **Files/artifacts**: `ls`/`find` the claimed packages, files, configs. A claimed CI workflow that doesn't exist is a gap, not a pass.
- **Tests**: run `colcon test` / `ctest` / `pytest` only if cheap (< ~1 min); otherwise cite the notes' recorded result and mark it "per notes, unverified today."
- **Tools**: `which`/`--version` for claimed installs (rosdep, compilers, simulators).
- **Git**: `git status`/`git log` for claimed commits.
- **Broken links**: verify relative links inside plan.md/notes.md resolve.

Status values: **done** (evidence), **partial** (started or adjacent evidence), **pending** (nothing found), **blocked** (needs user action, e.g., sudo), **unknown** (not verifiable from here — e.g., whether a reading was done).

### 5. Report

Output a status table in chat:

```
| Plan item | Status | Evidence / what's missing |
```

Then a short prose summary: the 1–3 most consequential gaps, ordered by impact (gates first, then items that unblock other items — e.g., "rosdep init blocks the rosdep check"), and any drift found between plan.md and the PDF.

### 6. Propose filling gaps one by one

Offer the pending/partial items as a single-select question (AskUserQuestion), most-impactful first, each option labeled with the item and a one-line "what doing it looks like." Include a "skip / stop here" option. After the user picks:

- Do that one gap fully (it may spawn sub-work, e.g., writing a CI workflow).
- Re-verify it, update its status, and offer the next gap the same way.
- Keep going until the user stops or all gaps are resolved.

Never batch-fill without asking — the user drives the order.

### 7. Record the outcome

If the user resolves any gap during the session, offer to fold the result into `notes.md` (via the `write_notes` skill's template) so the audit trail stays honest. Don't edit notes.md unprompted.

## Rules

- **Evidence over assertion.** "Done" requires something observed; mark unverifiable items "unknown" rather than assuming.
- **The "Done when" gate is never optional in the report** — it gets its own row even if everything else is done.
- **Don't inflate partials.** A related-but-different experiment (e.g., conda shadowing standing in for a stale-overlay test) is "partial," not "done."
- **plan.md is the contract; notes.md is the claim.** When they disagree, the workspace decides.
- Read-only audit by default: fixing gaps happens only after the user chooses them in step 6.
