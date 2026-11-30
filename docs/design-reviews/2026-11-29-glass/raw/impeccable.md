### Impeccable (pbakaus/impeccable): score 7/10 on this lens
The sheets do what the brief asked: the app steps back and nothing slams over it. The mobile sheet has one visible break, though. "+ Add a bill" (and probably every button built inside a sheet in the 390px view) keeps the desktop height, so its capsule collapses into a square-cornered box.

**Findings**
| # | Severity | Where | Problem | Rule (cited) | Fix |
|---|---|---|---|---|---|
| 1 | high | `light-mobile-income-setup.png`, "+ Add a bill"; `BudgetView.cpp:1576` (`makeButton` uses `asControl`, which fixes `kDesktopControlHeight`, `:178`) | The button is square-cornered and short. The radius is `controlHeight()/2` = mobile half-height (`:1111`), which is larger than half the button's real height, so Qt drops the arc. The other mobile controls are 44px capsules. | craft-floor "States… responsive composition"; rubric H4 "Visual consistency"; brief A4, B2 | Call `setFixedHeight(controlHeight())` on every button created inside a sheet, or run the control-height pass on the sheet's children before it is shown. |
| 2 | med | Income setup, remove-bill "×" and the "+" in "+ Add a bill" (`BudgetView.cpp:1544`, `:1576`) | Unicode glyphs stand in for icons. The nav uses drawn icons, so these look like they came from a different set. | craft-floor `skill-ban-glyph-icons` | Use drawn x-mark and plus icons from the same set and stroke weight as the nav icons. |
| 3 | med | Light budget-conflict, focus on "Update existing budget" (`BudgetView.cpp:1166`, `palette(text)`) | The focus ring on the primary button is black around a blue fill. It is the heaviest mark on the sheet and does not match the accent rings used everywhere else. | rubric H4; brief A9 ("2px accent border") | Use a 2px accent ring with a 2px gap in the sheet colour, or a lighter accent shade on the primary button. |
| 4 | low | Mobile shots, right edge of the backdrop | The scrollbar gets blurred into a dark vertical band, a seam in the frosted surface. | craft-floor "Browser surfaces… the parts you did not draw still carry the design" | Hide the scroll bars before `grab()`, or grab the viewport only. |
| 5 | low | Every page, the "Expense saved." line at the bottom | Unstyled status text stays on screen after the action, on every page. | rubric H1 "Confirmation of user actions" (should be timely, not permanent); craft-floor "States" | Give it a style and let it fade out after a few seconds. |
| 6 | low | Budget-conflict body text, "Dec / 19, 2026." | A date breaks across two lines, leaving an orphan. | craft-floor "Type… balanced" | Use non-breaking spaces inside formatted dates. |

**Bolder or quieter:** the overall level is right, so do not go bolder. Make a small cut on the dashboard instead. The accent-coloured category names ("Dining out", "Groceries"), the tinted hero card and two accent links all compete for attention. Make the category names ink-coloured, so the accent stays for actions only (quieter.md, rubric "Visual Noise Floor").

**What already works**
- The single blurred, tinted snapshot behind each sheet, with flat fills and no glows. The step-back effect is earned, not decoration.
- The button order on Delete: Cancel is the default, and on mobile it is stacked first in the thumb zone. Mobile sheets become bottom sheets with only the top corners rounded.
- Contrast holds on the composited pixels (worst 4.95:1), and all 27 behaviour checks pass.

**Conflicts with project rules**
- craft-floor `skill-ban-hero-metric` (big number, small label, supporting stats) conflicts with brief B3 ("one hero figure per page at about 34pt/600"). The dashboard's $282.55 card is that template. The project rule stands.

**Brief compliance**
| Brief ID | Status | Evidence |
|---|---|---|
| A1 | Met | `GlassSheet.cpp:71`: one `QGraphicsBlurEffect`, snapshot only. No backdrop text is readable in any shot. |
| A2 / C1 | Met | contrast.txt, worst 4.95. |
| A3 / A4 | Partly | The 10/14/20 radii and half-height capsules are in place, but finding 1 breaks the capsule on mobile. |
| A7 / D2 | Met | BezierSpline (`:417`), and close is shorter than open, scaled from the current point (`:472`). |
| A9 | Partly | Accent rings work, except the primary button (finding 3). |
| A12 / D3 | Met | The shadow is painted on the backdrop in light mode only (`:107–171`). Dark mode uses the rim. |
| B2 | Partly | Mobile sheet buttons are 44px tall, but "+ Add a bill" is not. |
| B10 | Met | `dark-mobile-delete-confirm.png` |

Files reviewed:
- /private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/BudgetView.cpp
- /private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/GlassSheet.cpp
