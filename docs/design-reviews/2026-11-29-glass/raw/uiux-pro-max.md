### UI/UX Pro Max — score 7/10 on this lens
The sheet gets the critical hygiene right (contrast, focus trap, escape routes, reduced motion). The biggest miss is in the 390px view: one sheet control never gets the touch height, so it is too small and loses its capsule shape.

**Findings**
| # | Severity | Where | Problem | Rule (cited) | Fix |
|---|---|---|---|---|---|
| 1 | high | `light-mobile-income-setup.png`, the "+ Add a bill" button; `BudgetView.cpp:1576` with `asControl` at :178 | `makeButton` fixes the button at 32px. `applyControlHeight()` (:536) only runs when the view switches, so a button built inside the sheet in mobile view stays 32px. The capsule radius is `controlHeight()/2` = 22, which is more than half of 32, so Qt draws square corners (visible in the shot). | quick-reference §2 `touch-target-size` (44pt); §4 `consistency` | Build it with `setFixedHeight(controlHeight())`, or call `applyControlHeight()` after building the sheet's content. |
| 2 | med | Income-setup bill amount fields ("0.00"), `BudgetView.cpp:1540` | The amount column has no visible label. The placeholder is the only cue, and placeholder grey was not part of the contrast sample. | §1 `form-labels`, §8 `input-labels`; ux-guidelines.csv rows 43 and 54 ("Placeholder-only inputs") | Add a small muted "Per month" column caption above the amounts. Measure placeholder grey too. |
| 3 | med | Income-setup error label, `BudgetView.cpp:1581-1585` | The error appears once, under "+ Add a bill", far from the field that caused it. Focus does move to that field (B9), but the message itself is not inline. | §8 `error-placement`; ux-guidelines.csv row 55 ("Red border or summary only") | Insert the error label directly under the target field, or mark the field with the error border plus the text below it. |
| 4 | low | Primary button focus ring, `BudgetView.cpp:1166` (`light-desktop-budget-conflict.png`, black ring) | The ring is `palette(text)`, not the accent. That is defensible (an accent ring on an accent fill would be invisible), but it differs from A9 as written. | §1 `focus-appearance` (3:1 state contrast) | Keep it, and record the exception in the plan. |
| 5 | low | Remove-bill "×", `BudgetView.cpp:1547, 1561` | Every row's button has the same name, "Remove bill". After `deleteLater` on the focused row, focus is lost. | §1 `voiceover-sr`, `keyboard-nav` | Name it "Remove <bill>". After removal, move focus to the next row or to "+ Add a bill". |
| 6 | low | Bottom-nav QToolButton, `BudgetView.cpp:1192` and :440 | The box is 62 tall with 3px margins, so the button is 56px, but the radius is 16. That makes it a rounded rectangle, not a capsule. | §4 `consistency` | Use radius 28, or accept a rounded rectangle and note that against A4. |

**What already works**
- Measured contrast holds on the composited sheet (worst 4.95:1). Text is readable in all 4 modes (§1 `color-contrast`).
- The dialog behaviour meets §8 `dialog-focus` and §1 `escape-routes`: focus moves in, Tab stays inside, Escape, Cancel and a scrim click all cancel, focus returns to the opener, and the 27×4 automated checks all pass.
- On Delete, Cancel is the default and Delete is red (§8 `destructive-emphasis`). The blur is used only to show the window behind is dismissed (§4 `blur-purpose`). Motion is opacity plus an 8px rise and reverses mid-fade (§7 `interruptible`, `transform-performance`).

**Conflicts with project rules**
- §7 `exit-faster-than-enter` asks for an exit at 60–70% of the entry time. The approved D2 uses 150/200 = 75%. Keep D2; the gap is negligible.
- §7 `spring-physics` prefers springs. The approved D2 uses a cubic bezier. Keep D2.

**Brief compliance**
| Brief ID | Status | Evidence |
|---|---|---|
| A1 | Met | `GlassSheet.cpp:85-96`: one grab, 1/4 scale, blur 7, tint 0.22/0.42; the shots show no readable text behind |
| A2 | Met | contrast.txt worst 4.95; fill alpha comes from `kMinTextSurfaceAlpha` |
| A3 | Partly | Progress bar radius 3px (:1127-1128) and link buttons 10px on 24px (:1172) are not on the scale |
| A4 | Partly | Findings 1 and 6 |
| A5 | Met (QSS) | :1188 and :1195 `:checked` fill. I did not check the nav screenshots |
| A6 | Met | All three call sites use GlassSheet; the 390px bottom sheet fits |
| A7 | Met | Only progress drives opacity and rise; 200/150ms with the bezier |
| A8 | Met | behaviour-checks.txt |
| A9 | Partly | Finding 4 |
| A10 | Met in code | :399-401 and the opaque panel; macOS setting screenshots were not provided |
| A12 | Met | Shadow is painted by the backdrop in light mode only; no `QGraphicsDropShadowEffect` |
| B2 | Partly | Sheet buttons are 44px (`GlassSheet.cpp:311`); "+ Add a bill" is 32px (finding 1) |
