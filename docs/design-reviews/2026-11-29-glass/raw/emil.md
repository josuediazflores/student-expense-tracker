### Emil Kowalski (emilkowalski/skills) — score 8/10 on this lens
The sheet's motion is good: one ease-out curve, 200ms in and 150ms out, an 8px rise, and a close that reverses from wherever the sheet is. What holds the score back is a few smaller details: Reduce Motion drops the fade along with the movement, one button lost its capsule shape, and the backdrop does more drawing work on every frame than it needs to.

**Findings**
| # | Severity | Where | Problem | Rule (cited) | Fix |
|---|---|---|---|---|---|
| 1 | med | `GlassSheet.cpp:408-409, 454-456` | With Reduce Motion on, the sheet and scrim snap in and out with no fade at all. The brief allows this, but it is the weaker of its two options. | emil-design-eng SKILL.md, "prefers-reduced-motion": reduced motion means fewer and gentler animations, not zero; keep the opacity changes that help people follow what happened. | Keep the opacity animation when `reduceMotion_` is true and only set the rise to 0 (place() already does this). Use 200ms in and 150ms out as now. |
| 2 | med | `light-mobile-income-setup.png`, "+ Add a bill" (`BudgetView.cpp:1576`) | This button is drawn square and grey with a bottom edge, while every other button in the sheet is a capsule. It looks like a native button left in the middle of the restyled ones. | SKILL.md, "Unseen details compound" and "Cohesion matters". | Give it the same capsule button styling, or the text-link style used by `#incomePlanAction`, and check the 390px screenshot again. |
| 3 | low | `GlassSheet.cpp:155-172, 364, 369` | On each animation frame, `place()` repaints the whole backdrop. That repaint smooth-scales the 1/4-size blurred snapshot up to full window size again and goes through the offscreen `QGraphicsOpacityEffect`. The measured close takes 171-176ms against a 150ms target. | STANDARDS.md, "Performance": prefer transform and opacity, and keep the per-frame work cheap. | In `capture()`, scale the snapshot to window size once into a `QPixmap` and draw that 1:1. Only call `update()` on the region of the old and new sheet position. |
| 4 | low | `BudgetView.cpp:1160, 1165, 1187` | Pressing a button only changes its fill colour. QSS cannot scale a widget, so there is no `scale(0.97)` feedback. | SKILL.md, "Buttons must feel responsive". | Accept this as a Qt limit. Make sure the pressed fill is clearly different from the hover fill in both light and dark mode (for primary, `darker(115)` vs `lighter(110)` is fine). |

**What already works**
- The easing is the bezier (0.23,1,0.32,1). Closing reuses it from the current progress, and the close duration shrinks with how far the sheet has opened (`kCloseMs * from`). The close is quicker than the open, there is no ease-in, and the sheet never starts from scale 0.
- The blur is computed once. Fading from the sharp window to the blurred snapshot under the 0.88 sheet is the "blur masks the crossfade" technique working as intended.
- Page switches have no animation, and the touch bottom nav has no hover state. Both are correct.

**Conflicts with project rules**
- Emil's drawer pattern slides a bottom sheet in from its full height (`translateY(100%)` with `--ease-drawer` (0.32,0.72,0,1)). Brief A7 limits movement to 8px. I would leave the 8px rise as it is, because the owner approved that limit.

**Brief compliance**
| Brief ID | Status | Evidence |
|---|---|---|
| A5 (instant page switch) | Met | There is no animation code in BudgetView.cpp. |
| A7 | Met | Only opacity (through `QGraphicsOpacityEffect`) and the 8px y position animate, via one `QVariantAnimation`. |
| A8 (close reverses mid-fade) | Met | `finish()` at `:459-474`, and the check "Escape during the open animation" passes in all 4 modes. |
| A10 (Reduce Motion) | Partly | The rule is met, but the option chosen is "no fade" rather than "fade only" (Finding 1). |
| B1 (`:pressed` everywhere) | Met | `:pressed` rules exist for push buttons, primary buttons, links, push nav buttons and tool nav buttons. |
| C2 (no live blur) | Met | The blur is grabbed once in `capture()`. |
| C4 (no InQuad or ease-in) | Met | Bezier spline at `:417-418`. |
| D2 (200/150ms with the bezier and 8px rise) | Met, close slow | The constants are at `:41-43`. The measured close is 171-176ms (Finding 3). |
