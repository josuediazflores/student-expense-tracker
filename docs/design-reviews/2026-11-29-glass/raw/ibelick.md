### ibelick UI Skills (baseline-ui / fixing-accessibility) — score 8/10 on this lens
The sheet gets the baseline right: compositor-only motion, the blur runs once, there are no gradients or glows, tabular figures are on, and the dialog keyboard contract works. One real regression remains. In the 390px view, the "+ Add a bill" button renders as a square 32px box, so it breaks both the capsule rule and the touch-target rule.

**Findings**
| # | Severity | Where | Problem | Rule (cited) | Fix |
|---|---|---|---|---|---|
| 1 | high | `light-mobile-income-setup.png`, the "+ Add a bill" button (square grey box, about 31pt tall). `BudgetView.cpp:1576` calls `makeButton`, which calls `asControl` and sets `setFixedHeight(kDesktopControlHeight)` at `:178`. `applyControlHeight()` (`:536`) only runs when the view switches, so a button created inside a sheet in the mobile view stays 32px tall. It also gets `border-radius: 22px` from `%14` (`:1111`, `:1156`). That radius is more than half the height, so Qt drops the rounding and draws a square. | baseline-ui "Layout" (one consistent scale). Brief A4: radius must be exactly half the fixed height. Brief B2: 44px touch targets in the 390px view. | Have `asControl` use the current height (`controlHeight()`), or call `button->setFixedHeight(controlHeight())` right after `makeButton` in `showIncomeSetup`. Check every other `makeButton`/`asControl` call made while a sheet is open. |
| 2 | med | `showIncomeSetup` error path (`BudgetView.cpp:1581-1614`). The error label is announced and focus moves to the bad field, but the field has no link to the error. | fixing-accessibility §5: "errors must be linked to fields using aria-describedby" and "invalid fields must set aria-invalid". | On an invalid Save, call `target->setAccessibleDescription(error->text())` and mark the field invalid (for example a `[invalid="true"]` property with a 2px error-colour border). Clear both on the next edit. |
| 3 | low | `GlassSheet::setProgress`/`place()` (`GlassSheet.cpp:343-372`). Each animation frame recomputes `heightForWidth`, calls `setGeometry` on the panel, and `setSheetGeometry` triggers a full-window `update()` on the backdrop. The 8px rise is driven like a layout property rather than a transform. | baseline-ui "Animation": "NEVER animate layout properties (top…)". "SHOULD avoid animating … full-screen surfaces". | Compute the size once when the sheet opens. Use only `panel_->move()` per frame, and limit the backdrop repaint to the union of the old and new sheet rectangles. |
| 4 | low | `showIncomeSetup`, `:1587-1593`. Skip/Cancel is never set with `setEscapeButton`, so Escape and a scrim click skip the button's own click handler. The result is the same today, but it differs from the other two call sites. | fixing-accessibility §2: Escape must close dialogs, with consistent behaviour. | Add `sheet.setEscapeButton(skip)`. |

**What already works**
- Motion: 200ms in and 150ms out (measured at about 175ms), opacity plus an 8px rise only, a single blur on a snapshot, and Reduce Motion and Reduce Transparency both honoured (`GlassSheet.cpp:399-436`). This matches baseline-ui "Animation" and "Performance".
- Accessibility: the destructive delete defaults to Cancel, focus is trapped and then restored, Escape and the scrim both cancel, and the remove-bill button has an accessible name (`:1547`). The lead's behaviour checks show 27 of 27 passing in all 4 modes.
- Contrast: text on the composited sheet is at worst 4.95:1. There are no `qlineargradient` fills or glows, and tabular figures are on for the body font (`BudgetView.cpp:332`).

**Brief compliance**
| Brief ID | Status | Evidence |
|---|---|---|
| A2 / C1 | Met | contrast.txt worst 4.95:1 |
| A4 | Partly | Finding 1 (the mobile "+ Add a bill" button) |
| A7 / C2 / D2 | Met | `kOpenMs` 200, `kCloseMs` 150, opacity and position only, blur once |
| A8 | Met | behaviour-checks.txt |
| A12 / A14 | Met | Shadow drawn once in light mode only, flat fills, 1px rim |
| A13 | Met | `setFeature("tnum")` at `:332` |
| B2 | Partly | Finding 1 |
| B8 | Met | `kMargin` 24, `kSpacing` 12, bill rows 8 (`:1531`, `:1537`) |
| B9 | Partly | Focus and announcement are done; the field-to-error link is missing (Finding 2) |

**Conflicts with project rules**
- baseline-ui says "NEVER introduce custom easing curves" and "MUST use an AlertDialog primitive". Brief D2 and A6 deliberately approve a custom bezier and a hand-built sheet with hand-rolled focus handling. Both are accepted by the owner, so I am not flagging them.
- baseline-ui "Stack" (Tailwind, motion/react, `cn`) does not apply to a Qt app, so I skipped it.

Files reviewed:
- /private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/GlassSheet.cpp
- /private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/BudgetView.cpp
