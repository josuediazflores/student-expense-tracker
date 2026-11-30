### Emil Kowalski (emilkowalski/skills) — brief
The "smooth feeling" Huy wants comes from motion, not from the blur itself. The scrim and the panel have to fade in together over about 250ms on a strong ease-out curve, close faster than they open, and leave everyday actions like page switching un-animated.

**Keep from the inspiration**
| # | What (image + region) | Why it works (rule cited) | How to build it in Qt |
|---|---|---|---|
| 1 | ios-spotlight-glass: the frosted, dimmed home screen behind the Suggestions panel | It keeps the user in the same place instead of an abrupt switch, so the change does not jar (emil-design-eng SKILL.md "What is the purpose?") | Call `window()->grab()` once, blur that pixmap once (QGraphicsBlurEffect, radius 16, under the 20px limit in SKILL.md "Use blur to mask"), and draw it on a child overlay with a dim layer on top: `rgba(0,0,0,0.35)` in dark mode, `rgba(0,0,0,0.18)` in light mode. |
| 2 | ios-spotlight-glass: the panel appears in place, centered | Modals stay centered and do not scale out of their trigger (STANDARDS.md "Physicality") | Make the dialog a frameless child panel of the main window, not a top-level window, so it moves with its scrim. Fade opacity 0 to 1 and move it 8px up into place. Do not start it from size 0. |
| 3 | claude-ios-home: the selected "Chat" tab is a soft filled pill | It shows state with a fill, not motion (SKILL.md frequency table: things used tens of times a day get little or no animation) | Bottom nav `:checked` gets a background pill with radius equal to half its height. Switch it instantly, with no animation. |
| 4 | claude-ios-home: round buttons that respond when pressed | "Buttons must feel responsive" (SKILL.md "Component Building Principles") | QSS cannot scale a button. In `:pressed`, darken the fill one step (`darker(108)`) and add 1px of top padding, so the press shows instantly. |

**Avoid**
| # | What | Rule (cited) | Instead |
|---|---|---|---|
| 1 | Animating side-nav or bottom-nav page switches | Frequency table: tens of times a day means remove or cut back hard | Switch pages instantly. |
| 2 | Running QGraphicsBlurEffect live on the content while the scrim fades | "Only animate transform and opacity"; heavy blur is expensive (SKILL.md Performance) | Blur the pixmap once, then animate only the overlay's opacity. |
| 3 | Qt's default OutCubic or InQuad curves, or ease-in on close | "Never use ease-in"; built-in easings are too weak (STANDARDS.md "Easing") | Use custom bezier curves (rule 1). |
| 4 | Bounce when the panel lands | Avoid bounce in most UI (STANDARDS.md "Springs") | Plain ease-out with no overshoot. |

**Rules to enforce during the build**
| # | Rule | Check | Source |
|---|---|---|---|
| 1 | Opening uses the `QEasingCurve::BezierSpline` curve (0.23,1),(0.32,1),(1,1). The 390px bottom-sheet variant uses (0.32,0.72),(0,1),(1,1). | grep `addCubicBezierSegment`; grep finds no `OutCubic` or `InQuad` | STANDARDS.md "Easing" |
| 2 | Dialog opens in 240ms, mobile sheet in 380ms, and every close takes 180ms | grep `setDuration`; every value is 500 or less and close is shorter than open | SKILL.md duration table; checklist "Same enter/exit" |
| 3 | Closing mid-open reverses from the current value, not from the end | Click Cancel within 100ms of opening: the panel does not jump | STANDARDS.md "Interruptibility" |
| 4 | A pressable button changes on press within 1 frame | Each QPushButton or QToolButton rule has a `:pressed` style, including the bottom nav (currently missing at lines 1152-1157) | SKILL.md "Buttons must feel responsive" |
| 5 | The only animated properties are opacity and a short Y move of 8px or less | grep the QPropertyAnimation targets: only `opacity` and `pos` | SKILL.md "Performance" |
| 6 | With Reduce Motion on, only the opacity fade plays | Toggle the macOS setting: no movement | SKILL.md "prefers-reduced-motion" |

**Conflicts with project rules**
- A code comment at BudgetView.cpp:1082 says "Opaque surfaces... keep both macOS appearances readable." Translucent material goes against that intent. Keep the surface of each panel or card opaque, and make only the scrim behind it translucent.
- README.md and SPECIFICATIONS.md contain no design or animation rules, so I found no other conflicts.
