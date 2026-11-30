### ibelick UI Skills (baseline-ui / fixing-accessibility) — brief
The most important thing to get right is this: the "glass" must be a static, blurred snapshot under an opacity-only fade, inside one consistent radius and spacing scale. The text on top must stay opaque and readable. Blur and translucency are the backdrop only, never the content surface.

**Keep from the inspiration**
| # | What (image + region) | Why it works (rule cited) | How to build it (concrete values) |
|---|---|---|---|
| 1 | ios-spotlight-glass: the whole background is blurred and dimmed behind the Spotlight UI | The blur is still while the UI is open. Only the reveal moves (baseline-ui "Performance": NEVER animate large blur/backdrop-filter; "Animation": animate only transform/opacity) | Before `exec()`, call `grab()` on the BudgetView. Scale the snapshot to 1/4 size, then scale it back up with `Qt::SmoothTransformation` (a cheap blur), or use `QGraphicsBlurEffect` with radius 24 once. Show it on a child `QLabel` overlay, with a dim layer on top: `rgba(0,0,0,0.25)` in light mode, `rgba(0,0,0,0.45)` in dark. Fade only the overlay's `QGraphicsOpacityEffect` from 0 to 1 over 150 ms with `QEasingCurve::OutCubic` (ease-out on entrance) |
| 2 | ios-spotlight-glass: the Siri Suggestions card is one large-radius container | One radius scale keeps corners consistent (baseline-ui "Design": use existing or default tokens) | Radius scale: 6 for small chips/progress bars, 8 for inputs and buttons, 12 for cards (`balanceCard`, `pageCard`, `QGroupBox`, `QTableWidget`), 16 for the dialog card. Replace today's mixed 2, 5, 6, 8 and 9 values |
| 3 | claude-ios-home: pill input bar and pill-shaped selected nav item | A filled pill shows the selected nav item more clearly than the current 2px top border | `QToolButton[navButton]:checked { background:%11; border-radius:16px; }` with `min-height:32px`. In QSS, the radius must equal exactly half the fixed height, otherwise Qt clips the corners |
| 4 | claude-ios-home: round icon buttons (menu, ghost) | Square, equal-size targets (baseline-ui "Layout": size-* for squares) | The bill remove button `×` (`BudgetView.cpp:1514`) is already 32x32. Give it `border-radius:16px` and keep its accessible name |
| 5 | claude-ios-home: very soft elevation under the floating bars | Uses the default shadow scale (baseline-ui "Design": SHOULD use default shadow scale) | Dialog card only: `QGraphicsDropShadowEffect` with blurRadius 30, offset (0,10) and colour `rgba(0,0,0,40)`. No shadow on cards inside the page |

**Avoid**
| # | What | Rule (cited) | Instead |
|---|---|---|---|
| 1 | The iridescent rim on Spotlight's search field and the coloured halo behind its icons | baseline-ui "Design": NEVER multicolor gradients, NEVER glow as an affordance | A 1px solid `%3` border |
| 2 | Translucent dialog or card surfaces over the blur | fixing-accessibility §7: ensure sufficient contrast | Keep the dialog card opaque (`%12`). Only the backdrop is see-through |
| 3 | Re-blurring every frame or animating the blur radius | baseline-ui "Performance" | Blur once per open, then fade opacity only |
| 4 | Scaling or sliding the dialog over 200 ms | baseline-ui "Animation": NEVER exceed 200ms for interaction feedback | Opacity fade of 150 ms or less |

**Rules to enforce during the build**
| # | Rule | Check | Source |
|---|---|---|---|
| R1 | Every `border-radius` in the stylesheet is in {6, 8, 12, 16} or equals half of a fixed height | Grep `border-radius` in `BudgetView.cpp` | baseline-ui "Design" (tokens) |
| R2 | Dialog margins and spacing use the 4px scale: margins 24, spacing 12, bill rows 8. The current 20/18 margins and 10 spacing (lines 1457-1458) are replaced | Grep `setContentsMargins` and `setSpacing` | baseline-ui "Stack" (default scale) |
| R3 | Escape and Cancel still close the dialog. Cancel stays the default button on delete. Focus starts in the dialog and returns to the trigger on close. The overlay is removed on every exit path | Manual keyboard test of all three dialogs. Screenshot after Escape shows no leftover overlay | fixing-accessibility §2, §3; baseline-ui "Interaction" (AlertDialog for destructive actions) |
| R4 | Text on the dialog card has at least 4.5:1 contrast in light and dark mode | Measure the colour pairs from a screenshot | fixing-accessibility §7 |
| R5 | One overlay owner with a fixed stacking order (content, then overlay, then dialog) and no stray `raise()` calls | Grep `raise()` | baseline-ui "Layout" (fixed z-index scale) |
| R6 | Money amounts use tabular figures: `QFont::setFeature("tnum",1)` (Qt 6.7+). No letter-spacing changes | Grep `setFeature` and `setLetterSpacing` | baseline-ui "Typography" |

**Conflicts with project rules**
- None. README.md and SPECIFICATIONS.md set no visual rules.
- baseline-ui's "Stack" items (Tailwind, motion/react, Radix) cannot apply to Qt, so I translated them into the equivalents above.
- baseline-ui says "NEVER add animation unless requested". I read Huy's "smooth feeling" as asking for the one 150 ms fade only.
- Rounded corners on a top-level `QDialog` need `Qt::FramelessWindowHint` plus `WA_TranslucentBackground`, which removes the native title bar. The owner must accept that trade-off, or keep native dialog windows and apply the glass only to the in-window overlay.

Files used: `/Users/tranquanghuy/.claude/design-specialists/repos/ibelick_ui-skills/skills/baseline-ui/SKILL.md`, `/Users/tranquanghuy/.claude/design-specialists/repos/ibelick_ui-skills/skills/fixing-accessibility/SKILL.md`, `/private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/BudgetView.cpp` (stylesheet lines 1083-1183, dialogs lines 1397-1586).
