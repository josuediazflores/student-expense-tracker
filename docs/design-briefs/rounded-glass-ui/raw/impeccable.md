### Impeccable (pbakaus/impeccable) — brief
The surfaces need to get quieter and the modal needs to get bolder: take borders off the chrome, use one radius scale, and make the dim-and-blur backdrop behind a dialog the only glass in the app.

**Keep from the inspiration**
| # | What (image + region) | Why it works (rule cited) | How to build it (concrete values) |
|---|---|---|---|
| K1 | ios-spotlight-glass.png, whole background: the home screen stays visible behind the panel, blurred and dimmed | Blur is used as a specific effect (it marks that a dialog has focus), not as decoration (craft-floor.md:34). It is the one authored motion moment (craft-floor.md:13) | Add a child overlay to `window()`. Run `grab()`, scale the pixmap to 1/4 size with `Qt::SmoothTransformation`, blur it with `QGraphicsBlurEffect` at radius 6 through a `QGraphicsScene` render, then scale it back up. Paint a scrim over it: `rgba(0,0,0,0.25)` in light mode, `rgba(0,0,0,0.45)` in dark. Fade with `QPropertyAnimation` on a `QGraphicsOpacityEffect`: 0 to 1 over 180 ms with `QEasingCurve::OutExpo`, and 120 ms out |
| K2 | Spotlight, the "Siri Suggestions" panel: a large rounded group shown by its fill, with no outline | Elevation is declared once (craft-floor.md:46), and borders that do no work are removed (distill.md:53) | Make the sheet a frameless `QDialog` (`Qt::FramelessWindowHint`, `WA_TranslucentBackground`) with an inner `QFrame#sheet { background: %12; border-radius: 16px; padding: 24px; }` centred on the parent |
| K3 | claude-ios-home.png, bottom tab bar: the selected tab is a filled capsule | Tint replaces one-sided strokes (craft-floor.md:35) | `QToolButton[navButton="true"]:checked { background: %11; border: none; border-radius: 14px; }`. Delete `border-top` (BudgetView.cpp:1154-1156) |
| K4 | Claude, the composer: a pill field with round icon buttons | Pills are for small controls (craft-floor.md:46) | Buttons get `min-height: 32px; border-radius: 16px`. Inputs get `border-radius: 10px` |
| K5 | Claude, overall: almost no colour, with one accent mark | Removes decoration that serves no purpose (quieter.md:66-69) | Keep the system `accent` as the only colour. Remove the 1px `%3` borders wherever a fill already separates the element (QGroupBox, page cards, QTableWidget) |

**Avoid**
| # | What | Rule (cited) | Instead |
|---|---|---|---|
| A1 | Translucency on every surface (Spotlight keyboard and panels) | craft-floor.md:34 | Keep cards, nav and tables opaque, which the code comment at line 1082 already intends |
| A2 | Hairline border plus soft shadow together (the circular top buttons in the Claude image) | craft-floor.md:46, the "ghost card" | Light mode: `QGraphicsDropShadowEffect` with offset (0, 8), blur 32 and `rgba(0,0,0,0.18)`, and no border. Dark mode: no shadow, just a `1px rgba(255,255,255,0.08)` border |
| A3 | Text on a see-through panel (the low-contrast "Search" placeholder in the Spotlight image) | colorize.md:65, craft-floor.md:9 | Keep the sheet panel fully opaque. Only the scrim uses alpha |
| A4 | Copying Claude's serif display font or its orange | bolder.md:9 (do not add fonts or colours the surface does not already own) | Keep the system font and the palette accent |

**Rules to enforce during the build**
| # | Rule | Check | Source |
|---|---|---|---|
| R1 | One radius scale: 10 for fields, half the height for buttons, pills and progress bars, 14 for cards and tables, 16 for sheets | `grep -o 'border-radius: [0-9]*px'` returns no 5, 6, 9 or 2 | craft-floor.md:46 |
| R2 | Blur and translucent fills exist only in the overlay helper | `grep -c QGraphicsBlurEffect` returns 1, and no `rgba(` appears in the QSS card rules | craft-floor.md:34 |
| R3 | All three modal paths (lines 1398, 1429, 1451) open through the overlay, and Esc or Cancel removes it | Screenshot each dialog in light and dark at desktop width and at 390px. After closing, `findChildren` finds no overlay left | craft-floor.md:14, polish.md:73 |
| R4 | Sheet text reaches at least 4.5:1 contrast, and large text at least 3:1, in both modes | Measure the contrast on the screenshots | craft-floor.md:9 |
| R5 | Shadows always have an offset and a soft blur, never a zero-offset glow | Grep `setOffset`: y is 6 or more and blur is 24 or more | craft-floor.md:10 |
| R6 | Focus stays visible and follows the new radii. When reduced motion is on (macOS `accessibilityDisplayShouldReduceMotion`), the overlay appears without the fade | Tab through each sheet. Turn on Reduce Motion and confirm the overlay appears instantly | polish.md:74, foundations.md:37 |

**Conflicts with project rules**
- None. README.md and SPECIFICATIONS.md contain no design rules. One thing to know: on macOS, `QMessageBox` draws its own native window, so a QSS radius will not round it. To meet R3, the two confirmation boxes need to move to the same frameless `QDialog` sheet helper. That is a small behaviour change Huy should approve.
