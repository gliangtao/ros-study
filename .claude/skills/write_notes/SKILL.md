---
name: write_notes
description: Write notes.md for a ROS 2 study day folder (study/<DayId>-<Topic>/), in parallel with plan.md, summarizing theory, pitfalls, questions & answers, practices, and gates passed. Use when the user asks to write day notes, summarize a study day, or invokes /write_notes.
---

# write_notes

Write `notes.md` inside a study day folder, alongside that day's `plan.md`. Notes record what was **actually studied and done** — never what was merely planned.

## Procedure

1. **Resolve the day folder.** Match the user's argument (day number, topic, or path) against `study/*/`. If it is missing or ambiguous, list the folders and ask — do not guess between candidates.
2. **Read the day's `plan.md`.** Extract: Study/Theory lines, Build/Code/Scenario items, "Done when", "Check after answering", any lab pass criteria, and the close-out method. These define the Gates section and the day's expected shape.
3. **Gather the day's real content from the session**: commands run and their results, build/test output, errors hit and fixes, concepts explained, files created or changed. If session context is lost (resuming a later day), reconstruct from artifacts — `git log`, `git status`, build/test logs, file mtimes — and label reconstructed parts in the notes.
4. **Check the target first.** If `notes.md` already exists, read it and merge/update rather than clobber; tell the user what changed.
5. **Write `notes.md`** using the template below. Dense and factual: every claim traceable to something observed, run, or verified that day.

## Template (section order is fixed)

```markdown
# Day <NN> notes — <Topic>

Dates: <YYYY-MM-DD[ → ...]> · <environment: OS, ROS distro, key tool versions>

## Theory

<The day's conceptual core as understood *after* the work, not the plan's wording.
Each concept: what it is, why it matters, how it was verified. Tables for comparisons.>

## Pitfalls

<Numbered failure log. Per entry: what broke → how it was found (exact error text) →
fix → the general rule. Include dead ends, wrong assumptions, and environment traps —
not only real bugs. A day with zero failures still gets this section: record the traps.>

## Questions & Answers

<Q&A pairs raised and resolved this day. Q as asked; A with evidence (file, command
output, installed fact). Mark unresolved questions explicitly as OPEN.>

## Practices

<What was built/changed/run, with verification: package or file table, test counts,
copy-pasteable commands that work, artifacts created, .gitignore changes.>

## Gates passed

<Map each plan gate to a status — "Done when" criterion, "Check after answering"
items, lab pass criteria. Status: passed / partial / pending, each with evidence or
what is missing. Never mark passed without evidence.>

## Close-out (optional — include when the plan's daily method asks for it)

<Three short notes: what broke, how you found it, what you would change in a real
vehicle/robot.>
```

## Rules

- **Ground everything.** No concept claim from memory alone; cite the command output, file, or install fact that establishes it. Anything asserted from general knowledge but not verified that day gets an `(unverified)` label.
- **Gates are honest.** "Pending" and "partial" are valid statuses. Do not inflate.
- **Leave `plan.md` untouched.** Notes parallel the plan; they never replace or edit it.
- **Keep the notes self-contained.** A reader six months from now should understand the day from `notes.md` + `plan.md` alone.

## Code quality bar

Any code written during a study day is written production-ready from the start —
the concise version, not a toy version to be fixed later. The standard set by the
expert review of `goal_action_server_cpp` (day 02):

- **Bounded resources.** No unbounded threads or queues. Cap concurrency and
  queue depth; reject or abort excess work at admission so every caller receives
  a terminal goal state.
- **Deterministic lifecycle.** Own every thread you create; join in the
  destructor; stop ingress (reset the server) before tearing down. Never detach
  a thread that captures `this`.
- **Immutable snapshots.** Long-running operations read configuration from a copy
  taken at start, swapped atomically under a mutex — never live mutable state.
- **Validate before commit.** Check the whole parameter/event batch, stage onto
  locals, commit only if all pass — all-or-nothing semantics.
- **Delete what must not be copied.** Thread-owning types delete copy
  constructor/assignment.
- **Document the locking and the why.** One line per mutex stating what it guards;
  comments carry design decisions and traps, not narration of obvious code.
