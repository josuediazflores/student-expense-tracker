### awesome-design-md brand reference (Apple primary, Claude neighbour) — brief

The build has to use one strict radius ladder and one real blurred, tinted backdrop behind every dialog. Rounding every rectangle and laying a flat grey block over the window would read as an imitation of Apple's look, not the look itself.

**About the name:** my source calls the effect "frosted-glass" (`apple/DESIGN.md:434`) or "backdrop blur" (`:397`), with a baseline of `saturate(180%) blur(20px)` (`:562`). Most people call it "glassmorphism". Apple's own words for it are "materials" and, on current iOS, "Liquid Glass", but those two terms are not in my source. Both brands are already saved in `~/.claude/design-specialists/repos/VoltAgent_awesome-design-md/design-md/{apple,claude}/DESIGN.md`.

**Keep from the inspiration**
| # | What | Why (rule) | How to build it in Qt |
|---|---|---|---|
| 1 | The blurred, darkened home screen behind the search UI (spotlight image, middle area) | Blur that floats things over content is functional, not decorative (`apple:405`) | When a dialog opens, call `window()->grab()`, blur the image with `QGraphicsBlurEffect` (radius about 20) through a `QGraphicsScene`, and draw it on a child overlay that covers the whole window, including the nav. Tint it with `rgba(0,0,0,0.20)` in light mode and `rgba(0,0,0,0.40)` in dark mode. The tint values come from the image, not the source. Fade it in over about 200ms with `QPropertyAnimation` on a `QGraphicsOpacityEffect`. |
| 2 | The translucent suggestions panel (spotlight image, top) | Translucent surface over imagery (`apple:311`) | Make the dialog a `QFrame#sheet` inside the overlay, not a separate window, so the rgba colours really show the blur underneath. Light: `rgba(250,250,252,0.88)`. Dark: `rgba(42,42,44,0.88)` (`#2a2a2c`). Radius 18px (`rounded.lg`, `apple:417`). Border `1px solid rgba(0,0,0,0.08)`, or `rgba(255,255,255,0.10)` in dark (`apple:396`). |
| 3 | The search field shaped as a capsule (spotlight image, bottom) | Pills mark actions (`apple:418, 495`) | Primary buttons and the mobile bottom-nav "selected" chip get a pill shape: `border-radius` equal to exactly half of `min-height` (36px tall means 18px radius). |
| 4 | The tab bar where the selected chip sits inside the bar with matching curves (Claude image, bottom) | Radius hierarchy (`claude:321`) | The inner radius is the outer radius minus the inset. Example: an 18px sheet with 8px padding holds 10px items, so use 8px (`rounded.sm`). |
| 5 | Calm surfaces (Claude image) | Neutral canvas with white cards (`apple:304-305`) | Light: content `#f5f5f7`, cards and nav `#ffffff`, ink `#1d1d1f`. Dark: content `#252527`, nav `#272729`, cards `#2a2a2c`. Hairlines `#e0e0e0` (light) and `rgba(255,255,255,0.08)` (dark). |

**Avoid**
| # | What | Rule | Instead |
|---|---|---|---|
| 1 | Mixing Claude coral or its cream canvas with Apple blue | One accent only (`apple:501`); the Claude system's cream is its whole identity (`claude:535`) | Use the Apple chassis and keep the system accent `%4`. Borrow only the concentric-radius idea from Claude. |
| 2 | Shadows on cards or buttons (the Claude image's icon circles have them) | Apple uses no shadows on chrome (`apple:400, 502`) | Separate surfaces with a hairline and a surface step. No `QGraphicsDropShadowEffect`. |
| 3 | Rounding the sidebar, bottom bar or content pane | Full-bleed regions stay rectangular (`apple:505`) | Round only things that float: cards, the sheet, controls. |
| 4 | `border-radius: 9999px`, or the glossy gradient rim on the search pill | Qt draws a radius larger than half the height wrongly. No gradients (`apple:326`) | Set exact half-height radii and flat fills. |

**Rules to enforce during the build**
| # | Rule | Check | Source |
|---|---|---|---|
| 1 | Only these radii: 8, 11, 18, or half the height for pills. Today's 2/5/6/9 must go. | Grep every `border-radius:` in `src/BudgetView.cpp`. | `apple:507` |
| 2 | Every pill's radius is half its `min-height`. | Compare the pairs in the QSS. | `apple:418` |
| 3 | Every `QMessageBox` and `QDialog` (lines ~1398, 1429, 1451) opens over the blurred, tinted overlay, and the overlay is gone after it closes. | Screenshots at 390px and desktop, open and closed. No text behind the dialog is readable. | `apple:397, 405` |
| 4 | No drop shadows, no gradients. | Grep for `QGraphicsDropShadowEffect` and `qlineargradient`. Expect 0 hits. | `apple:502-503` |
| 5 | No weight 500 or bold. Headings use 600. | Grep for `font-weight: (bold\|500\|700)`. `homeBudgetLink` needs changing. | `apple:363, 504` |
| 6 | Muted text has at least 4.5:1 contrast on both canvases. Keep `#5b6169` and `#afb3ba`; don't swap in `#7a7a7a`. | Contrast calculation. | `apple:319` (that grey is for disabled text only) |

**Conflicts with project rules**
- None. The README and SPECIFICATIONS have no visual rules. One note: Apple's brand blue is `#0066cc`, but the app follows the macOS system accent. I recommend keeping the system accent, since it is the platform's own version of the same "one blue accent" idea.
