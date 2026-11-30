# Design brief: rounded corners and a glass backdrop

- **Date:** 2026-11-29
- **Target:** SCU Student Budget (Qt 6 Widgets). The stylesheet is in `src/BudgetView.cpp` (about lines 1075–1185) on `huy/ui-navigation`.
- **Inputs:** [request.md](request.md), [inspiration/](inspiration/) (iOS Spotlight over a blurred home screen; Claude iOS home), and the eight critic briefs in [raw/](raw/).
- **Brand reference:** Apple, with Claude as the neighbour (`awesome-design-md/design-md/{apple,claude}/DESIGN.md`).

## The style has a name

- Most people call the blurred, see-through background **glassmorphism**.
- Apple calls it **materials**. The 2025 iOS 26 version is **Liquid Glass**.
- The soft, round-cornered look in the Claude screenshot is close to **Soft UI**.
- Apple's corners are **continuous corners** (a "squircle"). QSS can only draw ordinary circular arcs.
- The dimmed layer behind a dialog is called a **scrim**.

The style is already saved in three places:

- The `apple-design` skill (`~/.claude/skills/apple-design`) covers translucent materials, depth and spring motion.
- The Apple and Claude `DESIGN.md` files in `awesome-design-md` hold the brand tokens.
- This brief is now the version for this app.

## Direction

Opening something should feel like the app steps back, not like a grey block slams over it. The window behind a dialog blurs and dims. A frosted, round-cornered sheet fades in on top. It may be translucent, as long as its text stays readable (see A2). Everything else gets quieter: one radius scale, capsules for controls and the selected tab, no outlines where a fill already separates things, and no shadows on anything at rest.

## What I verified

| Claim | Check | Result |
|---|---|---|
| The stylesheet mixes radii | `grep border-radius` | 2px ×2, 5px ×1, 6px ×3, 8px ×1, 9px ×3. All critics were correct. |
| The bottom nav shows selection with a top border and has no `:pressed` style | Lines 1152–1157 | Correct (Emil, Impeccable, Taste). |
| A comment at line 1082 says "Opaque surfaces and system colors keep both macOS appearances readable" | `sed -n 1082p` | Correct. This brief keeps cards opaque because of it. |
| Glass hurts text contrast | Sampled pixels in the Spotlight image | White label on the grey tray: **2.75:1**. "Search" placeholder on the field: **1.95:1**. Both fail 4.5:1, so the sheet stays solid. |
| The Claude screen has readable contrast | Sampled pixels | Placeholder 4.69:1, headline 12.6:1. Both pass. |
| The current muted text passes on solid surfaces | Computed | #5b6169 on #ffffff 6.25:1. #afb3ba on #2c2c2f 6.62:1. #5b6169 on #f6f6f6 5.79:1. |
| The cited Apple rules exist | `apple/DESIGN.md` lines 397, 405, 417, 434, 502, 505, 507 | All present. "Liquid Glass" and "Glassmorphism" exist in `styles.csv` at lines 4 and 15. |
| QSS can't do the blur | Qt knowledge | Correct. QSS has no `backdrop-filter`, `box-shadow` or transitions. The blur needs C++: grab the window, blur it once and paint it. The brand-ref critic named the CSS value `saturate(180%) blur(20px)`, which only applies to the web. |

No critic misread the images.

---

## A. Consensus rules (2 or more critics)

**A1. Blurred, tinted backdrop behind every dialog**
- **From:** all 8 (taste K1, impeccable K1, vercel 1, uiux 1, emil 1, anthropic K1, ibelick 1, brand-ref 1)
- **Rule:**
  - When a dialog opens, call `window()->grab()` once.
  - Downscale the image to 1/4 with `Qt::SmoothTransformation`, run it through `QGraphicsBlurEffect` once (radius about 6–8 at 1/4 scale, which looks like about 24–32px), and scale it back up.
  - Paint it on one full-window child overlay, then lay a tint over it: `rgba(0,0,0,0.22)` in light mode and `rgba(0,0,0,0.42)` in dark mode.
  - Never animate or recompute the blur while the dialog is open.
- **Check:** grep finds `QGraphicsBlurEffect` exactly once. Screenshots of each dialog in light, dark and the 390px view show no readable text behind the sheet.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A2. Translucent surfaces are allowed when the text on them stays readable** *(amended 2026-11-29: Huy overrode the solid-surface rule for this branch, see E1)*
- **From:** taste A1/R2, impeccable A1/A3/R2, vercel A1, uiux A2, ibelick A2, anthropic K4, emil (conflicts)
- **Rule:** Any surface may be translucent if its colours keep text at 4.5:1 or better against what it actually composites to.
  - Sheet: `rgba(250,250,252,0.88)` in light mode and `rgba(42,42,44,0.88)` in dark mode, with a 1px rim (`rgba(0,0,0,0.08)` light, `rgba(255,255,255,0.10)` dark).
  - 88% is the minimum alpha for any surface with text on it. At 88%, muted text still passes in the worst case: 4.57:1 for #5b6169 on a light sheet over pure black, 4.62:1 for #afb3ba on a dark sheet over pure white. At 80% it falls to 3.74 and 3.54, which fail.
  - Translucency is pointless over a flat, one-colour background, so cards on the plain page ground stay solid unless something visible sits behind them.
- **Check:** Screenshot each translucent surface over the busiest content behind it, in light and dark mode. Measure text against the composited pixels: 4.5:1 or better for body and muted text, 3:1 for large text.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A3. One radius scale replaces 2/5/6/8/9**
- **From:** all 8 (the values differ; see D1)
- **Rule:** Fields 10px. Cards, group boxes and tables 14px. Sheet 20px. Buttons, selected nav item and progress bars use a capsule (A4). An inner radius equals the outer radius minus its padding.
- **Check:** `grep -o 'border-radius: [0-9]*px'` shows only 10, 14, 20 and half-height values.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A4. A capsule's radius is exactly half its fixed height**
- **From:** anthropic K3, ibelick 3, taste 2, brand-ref 3/R2, impeccable K4, uiux 2, vercel 2
- **Rule:** Every capsule sets `min-height` and `max-height` (or `setFixedHeight`), with `border-radius` = height/2, for example 36 and 18. Never use 9999px, because Qt draws it wrongly.
- **Check:** Compare the height and radius pairs in the QSS.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A5. The selected nav item is a filled capsule, with no top-border indicator**
- **From:** vercel 2, ibelick 3, taste 5, uiux 2, impeccable K3, emil 3, brand-ref 3
- **Rule:**
  - `QToolButton[navButton]:checked` and `QPushButton[navButton]:checked` get `background:%11` and a capsule radius.
  - Delete `border-top` (lines 1154–1156).
  - Switch pages instantly, with no animation.
- **Check:** Screenshot the sidebar (desktop) and the bottom bar (390px).
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A6. Replace native dialog windows with one in-window sheet helper (Approve, plan it)**
- **From:** uiux A3, taste R3, brand-ref 2/R3, emil 2, impeccable K2/conflicts, anthropic K4, ibelick (conflicts)
- **Why:** On macOS, `QMessageBox` and `QDialog` draw native windows that QSS cannot round. The three modal paths need to move to one sheet helper: delete confirmation (~1429), budget conflict (~1398) and income setup (~1451).
- **Rule:** It is a frameless child panel inside the overlay. It keeps its button roles: Cancel stays the default on Delete, and Escape still cancels. Behaviour stays the same and only the presentation changes.
- **Check:** No native dialog window appears. The sheet fits inside 390px.
- [x] Approve (plan it)  [ ] Reject — Note: approved by Huy 2026-11-29

**A7. Motion only when a dialog opens or closes**
- **From:** emil Avoid 1/R5, anthropic A4/R4, vercel A2, ibelick 3/4, taste R6, impeccable K1, uiux 5, brand-ref 1
- **Rule:**
  - Animate only opacity, plus at most an 8px upward move of the sheet.
  - No animation on page switches, hover or nav.
  - No bounce and no scale-from-zero. Closing is faster than opening (timing is in D2).
- **Check:** grep the `QPropertyAnimation` targets: only `opacity` and `pos`.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A8. The keyboard and every exit path still work**
- **From:** vercel R2/R3/A3, ibelick R3, uiux 1, anthropic R3, impeccable R3, emil R3
- **Rule:**
  - Focus moves into the sheet and Tab stays inside it.
  - Escape, Cancel and a click on the scrim all mean Cancel.
  - Closing during the fade reverses from where it is.
  - Focus returns to the control that opened the sheet.
  - The overlay is removed on every exit.
- **Check:** A keyboard-only run of all three dialogs. After closing, `findChildren` finds no overlay left.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A9. Focus rings stay visible on the new rounded controls**
- **From:** vercel R1, uiux 6, anthropic R6, impeccable R6
- **Rule:** Every rounded selector has a `:focus` rule with a 2px accent border.
- **Check:** Tab through each page and sheet and take screenshots.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A10. Respect Reduce Motion and Reduce Transparency**
- **From:** vercel R4, uiux 5, impeccable R6, emil R6
- **Rule:** With Reduce Motion on, the sheet appears with no movement and no fade, or with the fade only. With Reduce Transparency on, the backdrop has no blur and uses a solid `rgba(0,0,0,0.5)` scrim. Qt has no API for these settings, so this needs a small Objective-C++ file that reads `NSWorkspace`.
- **Check:** Turn on both macOS settings and take screenshots.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A11. Keep the system accent and the system font. Don't import Claude's colours or serif**
- **From:** anthropic A1, taste A2, impeccable A4, brand-ref A1
- **Rule:** No cream (#F9F8F6), terracotta (#D97757) or serif display font. `QPalette::Accent` stays the only colour.
- **Check:** grep for those hex values: 0 hits.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A12. No shadows on anything at rest**
- **From:** anthropic A3, taste A3, impeccable A2, ibelick 5, uiux 4, brand-ref A2
- **Rule:** No `QGraphicsDropShadowEffect` on cards, buttons or nav. Whether the sheet gets one is open; see D3.
- **Check:** grep `QGraphicsDropShadowEffect`: 0 or 1 hit, on the sheet only.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A13. Money amounts use tabular figures**
- **From:** vercel R6, ibelick R6
- **Rule:** `QFont::setFeature("tnum", 1)` (Qt 6.7 or later; this machine has 6.12) on amount labels and tables.
- **Check:** grep `setFeature`.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

**A14. No gradient rims, glows or glossy edges**
- **From:** ibelick Avoid 1, brand-ref Avoid 4
- **Rule:** Use flat fills only. If the sheet needs an edge in dark mode, use `1px rgba(255,255,255,0.10)`.
- **Check:** grep `qlineargradient`: 0 hits.
- [x] Approve  [ ] Reject — Note: approved by Huy 2026-11-29

## B. Single-critic findings

| ID | From | Rule | Check | Decision |
|---|---|---|---|---|
| B1 | emil R4 | Every button has a `:pressed` style, including the bottom nav, which has none today (verified) | grep `:pressed` | [x] Approve [ ] Reject |
| B2 | uiux R3 | In the 390px view, sheet buttons and inputs are 44px or taller (today they are 32px, at lines 201, 208, 1010 and 1476) | grep `setFixedHeight(32)` | [x] Approve [ ] Reject |
| B3 | taste R4/K3 | No readable text under 13pt, at most 5 type sizes, and one hero figure per page at about 34pt/600 (today the bottom nav uses 10pt) | grep `font-size` and `makeLabel(` | [x] Approve [ ] Reject |
| B4 | taste R5 / impeccable K5 | Remove the 1px `%3` outlines on group boxes, page cards and tables where a fill already separates them | grep `border: 1px solid %3`: at most 2 left | [x] Approve [ ] Reject |
| B5 | brand-ref 5 | Apple neutrals. Light: content #f5f5f7, cards #ffffff, ink #1d1d1f. Dark: content #252527, nav #272729, cards #2a2a2c | Compare the colours in the QSS | [x] Approve [ ] Reject |
| B6 | brand-ref A3 | Don't round full-bleed regions (sidebar, bottom bar, content pane). Round only things that float | Screenshot | [x] Approve [ ] Reject |
| B7 | brand-ref R5 | No bold or 500 weights; headings use 600 (`homeBudgetLink` is bold at line 1139) | grep `font-weight` | [x] Approve [ ] Reject |
| B8 | ibelick R2 | Dialog margins 24, spacing 12, bill rows 8 (today 20/18 and 10 at line 1457) | grep `setContentsMargins` | [x] Approve [ ] Reject |
| B9 | vercel R5 | An income-setup error moves focus to the first bad field and is announced | VoiceOver on an invalid Save | [x] Approve [ ] Reject |
| B10 | taste A1 | In the 390px view, the sheet becomes a bottom sheet with only its top corners rounded | Screenshot at 390px | [x] Approve [ ] Reject |

## C. Avoid

| ID | What | From | Instead | Decision |
|---|---|---|---|---|
| C1 | Text placed directly on glass (Spotlight measured 1.95:1 and 2.75:1) | vercel, impeccable, uiux, ibelick, taste | Text on glass only when its colours pass 4.5:1 on the composited result (A2) | [x] Approve [ ] Reject |
| C2 | A live blur or an animated blur radius | emil, vercel, ibelick | Blur once, then fade opacity only | [x] Approve [ ] Reject |
| C3 | A floating, blurred pill-shaped nav bar | taste A4 | A plain full-width bar with a capsule on the selected item only | [x] Approve [ ] Reject |
| C4 | Qt's default `InQuad` curve, or ease-in on close | emil A3 | A custom ease-out bezier (D2) | [x] Approve [ ] Reject |
| C5 | Copying the inspiration screens (Spotlight layout, Claude's mark or wordmark) | all | Take the principles only | [x] Approve [ ] Reject |

## D. Disagreements

| ID | Question | Positions | My recommendation | Decision |
|---|---|---|---|---|
| D1 | Exact radius values | Cards: 12 (vercel, ibelick), 14 (anthropic, uiux, impeccable), 16 (taste), 18 (brand-ref). Sheet: 16 (vercel, ibelick, impeccable), 18 (brand-ref), 20 (anthropic), 24 (taste) | **Fields 10, cards 14, sheet 20, capsules at half height.** 14 is the most common card value. 20 keeps the sheet clearly the outermost shape, so inner radii step down. | Approved: use the recommendation (Huy, 2026-11-29) |
| D2 | Fade timing and curve | 150ms (vercel, ibelick: under 200ms for feedback), 180ms OutCubic/OutExpo (anthropic, taste, impeccable), 200 in / 140 out (uiux, brand-ref), 240 in / 180 out with bezier (0.23,1,0.32,1) and an 8px rise (emil) | **200ms in, 150ms out, using Emil's bezier, with an 8px rise.** It stays within ibelick's 200ms limit and keeps the "smooth" feel Huy asked for. | Approved: use the recommendation (Huy, 2026-11-29) |
| D3 | Shadow on the sheet | Yes, one soft shadow (ibelick, uiux, taste, anthropic optional). Light only, with a rim in dark (impeccable). None at all (brand-ref: Apple adds no shadows to chrome) | **Impeccable's split:** light mode gets offset (0,8), blur 32, `rgba(0,0,0,0.18)`. Dark mode gets a 1px `rgba(255,255,255,0.10)` rim and no shadow. A shadow doesn't show on a dark scrim anyway. | Approved: use the recommendation (Huy, 2026-11-29) |
| D4 | Is the sheet fully opaque or slightly see-through? | Opaque (taste, vercel, ibelick, impeccable, anthropic). 88–94% alpha (brand-ref, uiux) | ~~Opaque~~ **Superseded by E1: see-through at 88%** (brand-ref's values). That is the lowest alpha where muted text still passes in the worst case. | Approved: see-through at 88% (Huy overrode the solid rule, 2026-11-29) |
| D5 | Which controls become capsules | Every control, inputs included (taste). Buttons and the selected nav only, inputs at 10px (anthropic, impeccable, uiux, brand-ref) | **Buttons and the selected nav become capsules; inputs stay 10px.** Capsule text fields look odd in multi-field forms like income setup. | Approved: use the recommendation (Huy, 2026-11-29) |
| D6 | Sheet as a frameless top-level `QDialog` or a child panel inside the window | Top-level frameless (impeccable, anthropic). Child panel (uiux, brand-ref, emil, taste) | **Child panel inside the overlay.** It moves with the window, fits the 390px view, and needs no translucent top-level window. Settle this in the A6 plan. | Approved: use the recommendation (Huy, 2026-11-29) |

## E. Conflicts with project rules

| ID | Rule | Conflict | Default | Decision |
|---|---|---|---|---|
| E1 | `BudgetView.cpp:1082`: "Opaque surfaces and system colors keep both macOS appearances readable" | Glass on surfaces would break it | **Overridden for this branch (Huy, 2026-11-29):** readability depends on the colour choice, not on solidity. Leave the comment's wording as it is, and enforce A2's contrast check instead | [ ] Keep rule [x] Override on this branch |
| E2 | Anthropic frontend-design says to avoid default typefaces | Huy asked for an Apple look, which uses the system SF font | Use Apple's system font (SF Pro via the macOS system font) | [x] Keep the system font, confirmed by Huy 2026-11-29 |
| E3 | Native dialog windows (current behaviour) | A6 replaces them and removes the native title bar on dialogs | **Change (Huy, 2026-11-29): get as close to the inspiration as Qt allows.** See the notes below | [ ] Keep rule [x] Change rule |

### E3: building it as close as Qt allows

Huy asked for the closest match to the inspiration that Qt can do. These are the best options available, and the plan should use them:

| Effect in the inspiration | Closest Qt technique | Limit to accept |
|---|---|---|
| Live frosted backdrop | Grab the window when the sheet opens, downscale it to 1/4, blur it once with `QGraphicsBlurEffect` through a `QGraphicsScene`, then raise saturation slightly (about 1.2–1.8×, close to Apple's `saturate(180%)`) by painting with `QPainter` or adjusting the `QImage` | It is a snapshot, so content doesn't move behind the sheet. Grab again on resize |
| Apple's continuous corners on the sheet | Paint the sheet yourself in `paintEvent` with an antialiased `QPainterPath` squircle (a superellipse, or cubic segments that ease into the edges) instead of a QSS `border-radius` | QSS controls such as buttons and fields keep circular arcs |
| Translucent sheet showing the blur | Make the sheet a child widget of the overlay and paint `rgba(…,0.88)` over the blurred pixmap, so the translucency is real | None inside the window |
| Soft elevation | `QGraphicsDropShadowEffect` on the sheet only: light (0,8), blur 32, `rgba(0,0,0,0.18)`. Dark uses the 1px rim | Only one effect per widget, so put the shadow on a wrapper |
| Smooth open and close | `QPropertyAnimation` on opacity and `pos`, with `QEasingCurve::BezierSpline` (0.23,1)(0.32,1)(1,1): 200ms in, 150ms out, 8px rise | No GPU springs, but this reads the same |
| Same behaviour as a dialog | The sheet helper runs a local `QEventLoop`, so the call sites keep their current return values (Cancel, Escape, default button) | None |
| Reduce Transparency and Reduce Motion | A small `.mm` file that reads `NSWorkspace` | macOS only, which this app targets |
