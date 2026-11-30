### Taste Skill (Leonxlnx/taste-skill) — brief
Pick one rounded shape system and use one glass effect. The blur-and-dim belongs only to the layer behind a dialog, so it reads as a deliberate choice. Glass and soft shadows on everything would make it look like the average AI app.

**Keep from the inspiration**
| # | What (image + region) | Why it works (rule cited) | How to build it (concrete values) |
|---|---|---|---|
| 1 | ios-spotlight-glass: the home screen behind the overlay is blurred and dimmed, but you can still see it. | You keep your place while you decide. The source warns only at 2 or more glass layers (tells.md §1 "Glass panels"), so a single one is allowed. | Add a child `QWidget` overlay that fills the main window. When a dialog opens, call `grab()` on the window once, then blur it with a `QGraphicsBlurEffect` (blurRadius 28) rendered once into a pixmap. A cheaper option is to shrink it to 1/6 size and scale back up with `Qt::SmoothTransformation`. Paint the result, then fill over it with `rgba(0,0,0,0.22)` in light mode and `rgba(0,0,0,0.45)` in dark mode. |
| 2 | claude-ios-home: the text input is a capsule and the top icon buttons are circles. | "Square or fully round, chosen once" (tells.md §5). | Give every control a fixed height of 36 and `border-radius: 18px`. In QSS the radius must be no more than half the height, so set `min-height`/`max-height` explicitly. Side-nav buttons: 40 high, radius 20. The 32x32 "×" button becomes a circle with radius 16. |
| 3 | claude-ios-home: one mark and one line sit centred, and the rest of the screen is quiet. | One answer in the one-second look (critique.md pass 1; fix order "Hierarchy"). | Each page gets one figure, for example the remaining or per-day amount on the Dashboard, at about 34pt/600. That is at least 2.5x the body size. |
| 4 | claude-ios-home: the background is one tone step away from the white surfaces. | "Opaque surfaces one tone step from the ground" (tells.md §1). Thin rules are banned (tells.md §4). | Keep the ground at `%10` (#f6f6f6 light / #272727 dark) and cards at `%12`. Remove the 1px borders on the `QGroupBox` and `QTableWidget` frames. Cards use `border-radius: 16px`. |
| 5 | claude-ios-home tab bar: the selected tab is a filled capsule. | Highlight by contrast, not by a coloured bar (system.md, Type). | In `QToolButton[navButton]:checked`, use `background:%11; border-radius:18px;` and drop the 2px `border-top` indicator. |

**Avoid**
| # | What | Rule (cited) | Instead |
|---|---|---|---|
| 1 | Spotlight's translucent suggestions tray sitting on top of the blur | Glass is warned at 2 or more layers (tells.md §1). | The dialog or sheet panel is opaque `%12`, radius 24. On mobile it is a bottom sheet with radius 24 on the top corners only. |
| 2 | Claude's cream background with a terracotta accent | Banned together, and terracotta is banned alone (tells.md §3). | Keep the system `QPalette::Accent` the stylesheet already uses. |
| 3 | The soft shadow under Claude's resting circle buttons | Soft grey shadow under resting elements is banned (tells.md §1; critique.md §3 caps). | No shadow on anything at rest. Only the floating dialog panel may get a `QGraphicsDropShadowEffect` (blur 40, offset 0,12, `rgba(0,0,0,0.18)`). |
| 4 | A floating, blurred pill-shaped navigation bar | Warned (tells.md §2). The nav should have "no blur, transparency... floating pill" (system.md, Nav). | Keep a plain full-width bar on `%12`, with a capsule on the selected item only. |

**Rules to enforce during the build**
| # | Rule | Check | Source |
|---|---|---|---|
| 1 | Only three radius values: half the control height (16, 18 or 20, set by height), 16 for cards, 24 for dialogs and sheets. | Grep `border-radius` in the stylesheet: no 2, 5, 6, 8 or 9 left. | system.md, Radius; tells.md §5 |
| 2 | Exactly one translucent layer: the dialog backdrop. | Grep for `rgba(` and `setOpacity`: they appear only in the overlay code. | tells.md §1 |
| 3 | Dialogs open inside the window, over the blurred backdrop, and no native `QMessageBox` window appears. | Screenshot the delete confirmation, budget conflict and Welcome dialog at desktop size and in the 390 mobile view. The sheet should fit inside 390. | critique.md pass 10 |
| 4 | Nothing readable is under 13pt, and the app uses at most five type sizes, far apart (for example 13, 15, 20, 34). | Grep `makeLabel(` and `font-size`: the current 10, 11 and 12 sizes are gone. | system.md, Type; tells.md §5 "Nine nearly equal font sizes" |
| 5 | No 1px-outlined boxes. Fields, cards and tables are separated by tone, not outlines. | Grep `border: 1px solid %3`: at most 2 uses, both on input focus or state. | tells.md §4 |
| 6 | Opening a dialog fades in once, about 180ms with `QEasingCurve::OutCubic`, with no bounce or scale overshoot. | Read the code: one `QPropertyAnimation` on a `QGraphicsOpacityEffect`. | tells.md §7 |

**Conflicts with project rules**
- README.md and SPECIFICATIONS.md set no design rules, so the conflicts are with your request:
  - **Glass.** The request asks for it. The source warns at 2 or more layers, so I cap it at one, on the backdrop.
  - **Modals.** system.md (Forms) says "Never a modal". That rule is written for web forms and does not fit a desktop app's confirm dialogs, so I kept the dialogs.
- The source's checking scripts (gate.mjs, consistency.mjs, copy-lint) only run on web pages and cannot check a Qt app. The checks above are written as greps and screenshot tests instead.
- I checked against these files:
  - /Users/tranquanghuy/.claude/design-specialists/repos/Leonxlnx_taste-skill/skills/taste-skill/references/system.md
  - /Users/tranquanghuy/.claude/skills/design-taste-frontend/references/tells.md
  - /Users/tranquanghuy/.claude/skills/design-taste-frontend/references/critique.md
  - /private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/BudgetView.cpp (stylesheet at lines 1083-1172, dialogs at lines 1397-1586)
