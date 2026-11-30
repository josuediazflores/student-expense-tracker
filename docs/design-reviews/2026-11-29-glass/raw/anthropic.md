### Anthropic frontend-design — score 7/10 on this lens
The blur-and-step-back moment is a committed point of view and the one memorable thing in the app. Two visible flaws weaken it: a square "+ Add a bill" button in the 390px view, and a dark band along the backdrop's right edge on mobile.

**Findings**
| # | Severity | Where | Problem | Rule (cited) | Fix |
|---|---|---|---|---|---|
| 1 | high | `light-mobile-income-setup.png`, "+ Add a bill" at about y 1385 | It is the only square-cornered control on a sheet where every other button is a capsule, so the shape system breaks at the focal point. Cause: `makeButton` at `BudgetView.cpp:1576` is about 31px tall, but the QSS radius `%14` (`:1156`) is half of the 44px mobile height. Qt drops a radius larger than half the height. | SKILL.md:59 (restraint, quality floor); brief A4, B2 | Give `addAnother` the same mobile fixed height as the sheet buttons (44), or derive `%14` from each button's own height. |
| 2 | med | `light-mobile-income-setup.png` and `dark-mobile-delete-confirm.png`, right edge of the backdrop (x about 740–780) | A dark vertical band runs down the blurred backdrop. It reads as a rendering seam, not as glass. It probably comes from the inset crop and black ground in `frostedSnapshot` (`GlassSheet.cpp:93-95`). | SKILL.md:59 ("critique your own work… screenshots") | Fill the ground with the window colour instead of `Qt::black`, or clamp the edge pixels before blurring. Then re-shoot at 390px. |
| 3 | med | `light-desktop-budget-conflict.png`, "Update existing budget" | When focused, the primary capsule gets a 2px `palette(text)` (black) ring around the blue fill. It is the heaviest mark on a quiet sheet and draws the eye away from the content. | SKILL.md:59 ("one element… everything around it quiet"); brief A9 (accent focus border) | Use the accent colour with an offset or inner light ring, so focus stays visible without a black outline (`BudgetView.cpp:1166`). |
| 4 | low | `light-desktop-*` sheets | The light tint of 0.22 plus a sheet alpha of 0.88 makes the light sheet look like a solid grey card, so the "glass" barely shows. Dark mode reads better. | SKILL.md:59 (spend boldness in one place, so make it land) | Within the A2 contrast floor, try a lighter tint (about 0.16) and the full 1.6–1.8 saturation that E3 allows (`GlassSheet.cpp:30,36`). Re-measure contrast against `contrast.txt` afterwards. |
| 5 | low | Dashboard, "Ends Dec 19 · $3.84/day" | Meta strings joined with a middle dot are a template tell. | SKILL.md:43 (trait 5) | Optional: "Ends Dec 19, $3.84 a day". |

**What already works**
- Motion only answers the user's action (open and close of the sheet: 200/150ms, 8px rise, no page or hover animation). This is exactly SKILL.md:32's "motion that answers a person's action".
- The sheet copy is plain and action-named: "Update existing budget", "Choose another category", "Skip for now", "Delete the Dining out expense of $12.50 on Nov 29, 2026?" (SKILL.md:67).
- There are no eyebrows, no all-caps labels and no numbered markers. Hierarchy comes from weight 600 and size alone (SKILL.md:25-30).

**Conflicts with project rules**
- SKILL.md:21 asks for typefaces chosen deliberately, not defaults. The approved brief E2 keeps the macOS system font (SF Pro) for the Apple look. That stays a conflict, not a fix.
- SKILL.md:17 calls a big number with a small label the default treatment. The dashboard's $282.55 hero figure is required by brief B3 ("one hero figure per page").

**Brief compliance**
| Brief ID | Status | Evidence |
|---|---|---|
| A4 | Partly met | Sheet buttons and the nav are capsules, but "+ Add a bill" at 390px is square (finding 1). |
| A7 | Met | `GlassSheet.cpp:41-43,417` (BezierSpline, 200/150ms, 8px rise). |
| A11 | Met | System accent blue throughout, no cream, terracotta or serif in any shot. |
| A12 / A14 | Met | No shadows at rest and no gradients, judging by the shots. |
| E2 | Met (conflict logged) | The system font is used everywhere. |
| E3 (look as close as Qt allows) | Partly met | Continuous corners and a real translucent sheet are in place. The light-mode glass is under-expressed (finding 4) and there is a seam on mobile (finding 2). |
