### Vercel Web Interface Guidelines — score 8/10 on this lens
The sheet's motion, exits and focus handling follow the rules well. The weak spot is the income-setup form: its error appears far from the field that caused it, focus can land on the wrong field, the sheet has no scrolling for long content, and a click on the scrim throws away what was typed without a warning.

Paths below are relative to `/private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/`.

**Findings**
| # | Sev | Where | Problem | Rule (cited) | Fix |
|---|---|---|---|---|---|
| 1 | med | `src/BudgetView.cpp:1603-1610` | When the error is not about income, focus goes to the first bill that has an amount, whether or not that bill is the invalid one. | command.md:46 "focus first error on submit" | Have `saveIncomePlan` return the index of the bad field and focus that field. |
| 2 | med | `src/BudgetView.cpp:1581-1585` | There is one error label at the bottom of the form, under "+ Add a bill", far from the field that is wrong. | command.md:46 "Errors inline next to fields" | Put the label right under the field that failed, or move it there when the error happens. |
| 3 | med | `src/GlassSheet.cpp:349,357` | The sheet height is capped at the window height but has no scroll area. With many bills in a 720px window, rows get squashed or cut off. | command.md:73,76 "handle long content / very long inputs" | Wrap `content_` in a `QScrollArea` and keep the buttons outside it. |
| 4 | med | `src/GlassSheet.cpp:174-177`, `src/BudgetView.cpp:1593` | A click on the scrim or Escape discards typed income and bills with no warning. | command.md:49 "Warn before navigation with unsaved changes" | See Conflicts. |
| 5 | low | `src/GlassSheet.cpp:197-203,270` | The panel is a plain `QWidget` and the title is a plain `QLabel`, so VoiceOver does not hear a dialog role or a heading. The native `QDialog` had the dialog role. | command.md:23 "semantic … before ARIA", :24 headings | Give the panel `QAccessible::Dialog` and the title `QAccessible::Heading` through a `QAccessibleInterface`. |
| 6 | low | `src/BudgetView.cpp:1503-1509` | The amount fields have no validator and no input hint for numbers. | command.md:40 correct `type`/`inputmode` | Add `setInputMethodHints(Qt::ImhFormattedNumbersOnly)` and a `QRegularExpressionValidator`. |
| 7 | low | `src/BudgetView.cpp:1512,1538` | The placeholders don't end in "…", and "Bill name" shows no example. | command.md:47 | Use "Optional, e.g. 1200.00…" and "e.g. Rent…". |
| 8 | low | `src/BudgetView.cpp:1494` | The apostrophe in "what's" is straight. | command.md:65 curly quotes | Change it to "what’s". |
| 9 | low | `src/BudgetView.cpp:1469,1590` | "Delete" and "Save" are generic labels. | command.md:147 specific button labels | Use "Delete Expense" and "Save Income Plan". |
| 10 | low | `src/BudgetView.cpp:1613` | The error is announced as `Assertive`. | command.md:22 `aria-live="polite"` | Use `Polite`, since focus already moves to the field. |

**What already works**
- Closing reverses from the current progress, with the close time scaled to match (`src/GlassSheet.cpp:458-474`). This meets the "interruptible" rule at command.md:58.
- Reduce Motion skips the rise and the fade, and Reduce Transparency makes the sheet opaque (`src/GlassSheet.cpp:399-401,454`). Only opacity and position animate.
- Deleting asks for confirmation and Cancel is the default (`src/BudgetView.cpp:1471`). The icon-only × button has an accessible name (`src/BudgetView.cpp:1547`). Every control has a 2px focus border (`src/BudgetView.cpp:1145-1196`). Money amounts use tabular figures (`src/BudgetView.cpp:332`).

**Conflicts with project rules**
- command.md:49 (warn about unsaved changes) vs brief A8 (Escape and a scrim click always mean Cancel). Huy decides whether a scrim click on a form someone has typed into should ask first.
- command.md:145 (Title Case on headings and buttons) vs the app's sentence case everywhere ("Confirm delete", "Skip for now"). I am not flagging it, because the house style is consistent.

**Brief compliance**
| Brief ID | Status | Evidence |
|---|---|---|
| A7 | Met | Only `QVariantAnimation` drives progress, which sets opacity and `pos`. Timing is 200/150ms with the (0.23,1,0.32,1) bezier and an 8px rise (`src/GlassSheet.cpp:41-43,417-418`). |
| A8 | Met | Disabling everything behind keeps Tab in the sheet (`:374-395`). Focus returns to the opener (`:445`) and the destructor deletes the backdrop (`:297`). The lead's behaviour checks all pass. |
| A9 | Met | `:focus` 2px accent on fields, buttons and nav (`src/BudgetView.cpp:1145,1159,1189,1196`). |
| A10 | Met (code) | `AccessibilityPrefs` is read on every `exec()`. I saw no screenshots with the macOS settings turned on. |
| A13 | Met | `src/BudgetView.cpp:332`. |
| B9 | Partly | There is an announcement and a focus move, but focus can go to the wrong bill (finding 1) and the error is not inline (finding 2). |
| C2 | Met | One blur per sheet, never animated (`src/GlassSheet.cpp:84-96`). |
