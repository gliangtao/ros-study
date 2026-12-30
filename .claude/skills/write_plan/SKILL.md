---
name: write_plan
description: Write plan.md for a study day folder (study/<NN>-<topic>/) by transcribing that day from plan/ROS2_Study_Plan.pdf. Use when the user asks to create a day's plan, set up a new study day folder, or invokes /write_plan.
---

# write_plan

Create `study/<NN>-<topic-slug>/plan.md` for a given study day, transcribed faithfully from `plan/ROS2_Study_Plan.pdf`. The plan.md is a _transcription_, not a composition: it carries the PDF's day content into the repo, nothing more.

## Source document

`plan/ROS2_Study_Plan.pdf` — 24 pages, 28 days in 4 weekly sections:

| Section                                                      | Week | Days  | PDF pages (read with margin) |
| ------------------------------------------------------------ | ---- | ----- | ---------------------------- |
| 4. Week 1 — ROS 2 fundamentals and C++ engineering           | 1    | 1–7   | 5–7                          |
| 5. Week 2 — Kinematics, control, logging and diagnostics     | 2    | 8–14  | 7–11                         |
| 6. Week 3 — Automotive fault management, safety and OTA      | 3    | 15–21 | 12–16                        |
| 7. Week 4 — Integration, fleet management and interview prep | 4    | 22–28 | 16–21                        |

Days straddle page boundaries; always read a window of ≥3 pages covering the target day and confirm the day heading appears in the output. Section 8+ (pages 22–24) holds acceptance criteria, standards, resources, and the capstone checklist — not day content.

## Procedure

1. **Resolve the day.** Map the user's argument (day number and/or topic) to the day heading `Day <N> — <Title>` in the PDF. If the number is missing or two days could match, ask — do not guess.
2. **Read the right pages.** Use the Read tool with `pages:` covering the day's window from the table above (widen by ±1 page if the day's content is cut off). Days that own a lab block, interview-questions block, or concept table (e.g., Day 2's Ubuntu lab, Day 8's URDF-vs-USD table, Day 12's logging architecture) include them.
3. **Create the folder** `study/<NN>-<topic-slug>/` if it does not exist: `<NN>` zero-padded to 2 digits; slug = lowercase title, words joined with `_` (e.g., Day 1 → `01-workspaces_and_build_system`, Day 2 → `02-topics_services_actions`). If a folder for that day already exists with a different slug, ask before renaming.
4. **Write `plan.md`** in the established format (see below). If a plan.md already exists, read it and confirm with the user before overwriting — it may contain hand edits.
5. **Report** the folder path and the day title transcribed. Do not write notes.md — that is the `write_notes` skill's job.

## plan.md format

Match the existing day-01/day-02 files exactly: H1 title, then one `##` line per field, in the PDF's field order. Fields present for most days:

```markdown
# <Day N> — <Title> (as H1: "# Workspaces and build system" style — see existing files)

## Study: <...>

## Theory: <...>

## Build: <...>

## Code: <...>

## Scenario: <...>

## Done when: <...>

## Read: <markdown links, preserved as-is>

## Check after answering: <...>
```

Transcription rules:

- **Verbatim content.** Keep the PDF's wording, semicolon-separated lists, and link targets. Convert PDF link text to `[text](url)` markdown; if the URL is not recoverable from the text layer, keep the text and note `(link in PDF)`.
- **Include day-specific blocks** the PDF attaches to that day: lab command blocks (fenced `sh`), interview-question bullets, concept tables (as markdown tables), and any prose paragraph that sits under the day heading before the next day.
- **Include only that day's content.** Do not pull in adjacent days, weekly objectives, or section-level prose unless the user asks for them.
- **No additions.** Do not append status, checklists, or commentary to plan.md; those belong in notes.md via `write_notes`.

## Rules

- The PDF is the single source of truth; never invent a day's content from memory or from other days.
- Preserve the zero-padded day numbering in folder names so `study/` sorts chronologically.
- Leave `notes.md` alone; if the day folder already has one, the user may want `write_notes` run next.
