### Vercel Web Interface Guidelines — brief
The glass look must not cost keyboard users anything. While a dialog is open, focus stays trapped inside it. Esc and clicking the scrim both mean Cancel. The focus ring must stay visible on every rounded surface. The blur must sit behind an opaque dialog card, never behind text.

**Keep from the inspiration** (max 5)
| # | What (image + region) | Why it works (rule cited) | How to build it (concrete values) |
|---|---|---|---|
| 1 | ios-spotlight-glass.png, full background: the home screen is dimmed and blurred, not hidden | Overlays must not cover the focused element (command.md:35). The dialog stays on top and the scrim is inert | `QWidget` overlay sized to `window()->rect()` with `setFocusPolicy(Qt::NoFocus)`. Paint `window()->grab()` scaled to 1/4, smooth-scaled back up (cheap blur) or run through `QGraphicsBlurEffect` with radius 24. Add a scrim of `rgba(0,0,0,0.38)` in dark mode or `rgba(0,0,0,0.22)` in light mode |
| 2 | claude-ios-home.png, bottom pill tab bar, selected "Chat" | Interactive states are more prominent than rest (command.md:140) | `QToolButton[navButton]:checked { background:%11; border-radius:18px; }`. Hover uses a lighter fill. Focus adds a 2px accent border on top of both |
| 3 | claude-ios-home.png, round icon buttons at top left and top right | Icon-only buttons need a label (command.md:16) | Radius equals half the height (a 40px button gets 20px). Keep `setAccessibleName` and a tooltip, like the existing "Remove bill" button at BudgetView.cpp:1515 |
| 4 | ios-spotlight-glass.png, suggestion card, radius about 28px | Rounded containers | Sheet radius 16px, cards 12px (the current 9px at :1093-1094), inputs and buttons 10px |

**Avoid** (max 4)
| # | What | Rule (cited) | Instead |
|---|---|---|---|
| 1 | Spotlight's grey "Search" placeholder and white labels sitting directly on blurred grey | Interactive states increase contrast (command.md:140) | Keep the sheet itself opaque (`%12`, #ffffff or #2c2c2f). Only the scrim behind it is translucent |
| 2 | Animating the blur radius or the grab | Animate transform/opacity only (command.md:54) | Blur once, then fade only the overlay's `QGraphicsOpacityEffect` from 0 to 1 over 150ms |
| 3 | A fade that blocks Esc or a click | Animations must be interruptible (command.md:58) | Esc during the fade calls `reject()` straight away and stops the animation |
| 4 | A frameless dialog that loses its name or close path | Use semantic controls before ARIA (command.md:23) | If you use `FramelessWindowHint` plus `WA_TranslucentBackground` for rounded corners, call `setAccessibleName(windowTitle)` and keep `setEscapeButton` as it is now (:1406, :1437) |

**Rules to enforce during the build** (max 6)
| # | Rule | Check | Source |
|---|---|---|---|
| R1 | Every new rounded selector has a matching `:focus` rule with a 2px accent border. QSS has no `:focus-visible`; `:focus` is acceptable because macOS does not focus buttons on click | Grep the stylesheet: each `border-radius` selector has a `:focus` counterpart. Tab through every screen | command.md:31-33 |
| R2 | The overlay never takes focus. Tab cycles only inside the dialog. After it closes, focus returns to the control that opened it | Keyboard-only test of all 3 dialogs (:1398, :1429, :1451) | command.md:35, :18 |
| R3 | Esc, the scrim click and Cancel all give the same result. Cancel stays the default button on Delete | Click the scrim and confirm `DeleteChoice::Cancel` | command.md:100 |
| R4 | Reduced motion: when `NSWorkspace.accessibilityDisplayShouldReduceMotion` is set, the fade takes 0ms. The same check with `accessibilityDisplayShouldReduceTransparency` turns off the blur and leaves an opaque `rgba(0,0,0,0.5)` scrim | Toggle both macOS settings and take screenshots | command.md:53 (my extension: the source only covers motion) |
| R5 | Showing the income-setup error is announced and moves focus to the first bad field | Run VoiceOver on an invalid Save | command.md:22, :46 |
| R6 | Amount text uses tabular figures | `QFont::setFeature("tnum",1)` (Qt 6.7+) on amount labels and tables | command.md:68 |

**Conflicts with project rules**
- README.md and SPECIFICATIONS.md have no design or accessibility rules, so they create no conflict.
- The comment at BudgetView.cpp:1082 says "Opaque surfaces ... keep both macOS appearances readable", which looks like an earlier deliberate choice. Translucent cards would break it. I recommend keeping cards opaque and putting translucency only on the scrim, so Huy should confirm that split.
- Two things limit this brief: I read only the source rules (command.md), not the AGENTS.md context file, and the source is written for the web. All Qt mappings above are my translation of it.
