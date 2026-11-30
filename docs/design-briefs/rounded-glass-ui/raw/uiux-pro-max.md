### UI/UX Pro Max — brief
Above all, the blur and dim must sit only behind an open dialog or sheet, and content surfaces must stay opaque and readable. Glass belongs behind modals, not on the cards.

**Style name:** `styles.csv:4` calls this **Glassmorphism** (frosted, translucent, 10–20px blur). Apple's 2025 platform version is **Liquid Glass** (`styles.csv:15`), which is meant "sparingly" for navigation and controls, not for content. The rounded, soft-depth part of the look (the Claude image) is **Soft UI Evolution** (`styles.csv:20`, 8–12px radius, soft shadows, visible focus).

**Keep from the inspiration**
| # | What (image + region) | Why it works (rule cited) | How to build it (concrete values) |
|---|---|---|---|
| 1 | Spotlight: the home screen is blurred and dimmed behind the search UI | `blur-purpose` (quick-reference.md §4): blur signals a dismissible background | Before `exec()`: `window()->grab()`, scale it to 1/8 with `Qt::SmoothTransformation`, scale it back up (or use `QGraphicsBlurEffect` radius 16), paint it into a child overlay `QWidget` covering the window, then fill a scrim `rgba(0,0,0,0.35)` in dark mode or `0.20` in light mode |
| 2 | Claude: pill tab bar with a filled active pill | `nav-state-active`, `nav-label-icon` (§9) | `QToolButton[navButton]:checked { background:%11; border-radius:18px; }`. Remove the top-border indicator. Radius = height/2 |
| 3 | Claude: rounded input and circular icon buttons | `effects-match-style` (§4), Soft UI radius 8–12 (`styles.csv:20`) | One radius scale: cards and dialogs 14px, inputs and buttons 10px, pills = height/2. This replaces today's 9/6/5/2 values |
| 4 | Both images: the floating panel separates from what is behind it | `elevation-consistent` (§4) | Use one `QGraphicsDropShadowEffect` on the dialog's container frame only: blur 32, offset (0,8), `rgba(0,0,0,0.25)` |
| 5 | Spotlight: the panel fades in | `modal-motion`, `exit-faster-than-enter` (§7) | `QPropertyAnimation` on a `QGraphicsOpacityEffect`: 200ms `OutCubic` in, 140ms out |

**Avoid**
| # | What | Rule (cited) | Instead |
|---|---|---|---|
| 1 | Grey placeholder and labels on mid-grey glass (Spotlight "Search") | `color-contrast` (§1), `pro-rules.md:47` (measure the scrim on the real background) | Make the dialog card nearly opaque: `rgba(255,255,255,0.94)` light, `rgba(38,38,42,0.94)` dark (needs `WA_TranslucentBackground`) |
| 2 | Glass cards, tables or nav at rest | Liquid Glass "do not use for content layers" (`styles.csv:15`). Glassmorphism needs a vibrant background (`styles.csv:4`), and this app's flat background gives it nothing to show | Keep `#balanceCard`, `pageCard` and `expenseHistory` opaque |
| 3 | Native `QMessageBox` windows | QSS cannot round a native window frame | Use a frameless in-window sheet (child widget). It also fits the 390px mobile view |
| 4 | Icon-only circles (Claude ghost, menu) | `aria-labels` (§1) | Give every icon button `setAccessibleName` and a tooltip |

**Rules to enforce during the build**
| # | Rule | Check | Source |
|---|---|---|---|
| 1 | The sheet takes focus on open, Tab stays inside it, Esc closes it, and focus returns to the opener. Cancel stays the default on Delete | Keyboard test on the delete and budget-conflict sheets | `dialog-focus` (§8), `escape-routes` (§1) |
| 2 | Dialog text is at least 4.5:1 against the composed result | Screenshot the open sheet over the busiest page and measure | `color-accessible-pairs` (§6) |
| 3 | In mobile view, sheet buttons and inputs are at least 44px tall, with at least 8px gaps (today: 32px fields and a 32×32 remove button) | Grep `setFixedHeight(32)` and `setFixedSize(32` | `touch-target-size`, `touch-spacing` (§2) |
| 4 | Every radius comes from the 14/10/pill scale | `grep border-radius` in `BudgetView.cpp` shows only 14px, 10px, or height/2 | `consistency`, `effects-match-style` (§4) |
| 5 | When "Reduce transparency" or "Reduce motion" is on, the overlay is opaque and does not animate | Turn on macOS Accessibility, then Display, and open a sheet. Qt has no API for this, so it needs a small `.mm` calling `NSWorkspace.accessibilityDisplayShouldReduceTransparency` | `reduced-motion` (§1), `styles.csv:15` fallback "opaque" |
| 6 | Focus rings stay visible on rounded controls | Tab through and look for a 2px accent border on each control | `focus-states` (§1) |

**Conflicts with project rules**
- README.md and SPECIFICATIONS.md set no visual rules. The `BudgetView.cpp:1082` comment, "Opaque surfaces and system colors keep both macOS appearances readable", records a deliberate choice. Avoid #2 respects it, but if Huy wants glass on the cards too, he needs to decide that.
- The portfolio rules that were loaded (Resend, black theme) belong to a different project and do not apply.

Files: `/private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/BudgetView.cpp`, `/Users/tranquanghuy/.claude/design-specialists/repos/nextlevelbuilder_ui-ux-pro-max-skill/.claude/skills/ui-ux-pro-max/data/styles.csv`
