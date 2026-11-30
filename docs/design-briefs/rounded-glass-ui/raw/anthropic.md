### Anthropic frontend-design: brief

Above all, the build needs one committed signature moment, the dimmed and blurred sheet that opens over the app, with rounded corners in a clear size order around it. "Round everything the same" would just give the generic card kit.

**Keep from the inspiration**
| # | What (image + region) | Why it works (rule cited) | How to build it (concrete values) |
|---|---|---|---|
| K1 | ios-spotlight-glass: the whole background blurred and greyed behind the panel | Motion that answers an action and shows what changed is welcome (SKILL.md:32). Spend the boldness in one place (SKILL.md:59). | Make a full-window child `QWidget` overlay. In code: call `window()->grab()`, scale it to 1/4 size, run it through `QGraphicsBlurEffect` (radius 8, which looks like about 32px at full size), scale it back up and paint it. Then fill a tint on top: rgba(0,0,0,0.40) in dark mode, rgba(28,28,32,0.22) in light mode. Fade the overlay in with `QPropertyAnimation` on a `QGraphicsOpacityEffect`, 0 to 1 over 180ms, OutCubic easing. Remove it when the dialog closes. |
| K2 | Spotlight suggestions panel: a large-radius container with smaller radii inside it | Visual structure carries information, so radius should show hierarchy (SKILL.md:30, :42). | Use a radius ladder. Sheet/dialog 20px, card (`balanceCard`, `pageCard`; currently 9) 14px, field/button (currently 6) 10px, inner chips 6px. Nested radius = outer radius minus padding. |
| K3 | claude-ios-home: capsule input bar and capsule tab-selected state | A shape used only where it means something (SKILL.md:30). | Capsules only on the selected nav item and the primary button. QSS can't do % radius, so set a fixed height and radius = height/2 (for example `min-height:36px; max-height:36px; border-radius:18px`). |
| K4 | Spotlight search field: a thin light rim instead of a shadow | QSS has no box-shadow. A rim gives the panel an edge without extra decoration (SKILL.md:59). | Sheet border `1px solid rgba(255,255,255,0.10)` in dark mode, `rgba(0,0,0,0.08)` in light mode. Background is opaque `%12` (the existing card colour). The dialog needs `Qt::FramelessWindowHint` + `WA_TranslucentBackground` so its rounded corners show through. |
| K5 | Claude: one quiet type family, lots of empty space | Use one family (SKILL.md:19). | Keep the system font (SF on macOS). Titles 17pt semibold, body 12–13pt, line length under 80 characters (SKILL.md:23). |

**Avoid**
| # | What | Rule (cited) | Instead |
|---|---|---|---|
| A1 | Carrying over the Claude cream (#F9F8F6) and terracotta (#D97757) | Named as a generated-design tell (SKILL.md:39) | Keep the system accent the app already uses (`QPalette::Accent`) |
| A2 | One radius on every widget | SaaS-card kit default (SKILL.md:42) | The K2 ladder |
| A3 | `QGraphicsDropShadowEffect` on every card | Same soft shadow on every card (SKILL.md:42) | No shadow anywhere, or one only on the sheet |
| A4 | Blur and fade on page switches or hover | Scattered motion reads as generated (SKILL.md:32) | Animate only when a dialog opens or closes |

**Rules to enforce during the build**
| # | Rule | Check | Source |
|---|---|---|---|
| R1 | Radii use only 6/10/14/20 or height/2 | Grep `border-radius:` in the QSS: no 2, 5, 8 or 9 left (the progress bar is the only exception allowed) | SKILL.md:42 |
| R2 | Every modal (both `QMessageBox` uses, the `QDialog` at ~1451, the details dialog) opens over the blurred, tinted overlay | Screenshot each modal in dark mode, light mode and the 390px view | SKILL.md:32 |
| R3 | The overlay is removed on accept, reject and Esc | Close each way, then screenshot: no leftover tint | SKILL.md:59 |
| R4 | The fade is 200ms or less and only on open/close | Read the `QPropertyAnimation` durations in code | SKILL.md:32 |
| R5 | Text on the sheet keeps at least 4.5:1 contrast against the opaque sheet, not against the blur | Measure muted text #5b6169 on #ffffff and #afb3ba on #2c2c2f | SKILL.md:59 |
| R6 | Focus rings stay visible on capsule buttons | Tab through a dialog and screenshot | SKILL.md:59 |

**Conflicts with project rules**
- SKILL.md:21 says not to use default typefaces. Huy asked for an Apple look, and the brief's own words win (SKILL.md:45). The system font (SF) stays. Huy can override this.
- SKILL.md:42 warns against rounded corners everywhere, but the request asks for exactly that. I resolved it with the K2 ladder rather than refusing it.
- README/SPECIFICATIONS have no visual rules, so nothing else conflicts.

Files read:
- /Users/tranquanghuy/.claude/design-specialists/repos/anthropics_skills/skills/frontend-design/SKILL.md
- /private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/BudgetView.cpp (stylesheet at lines 1083–1183, modals at 1397–1586)
