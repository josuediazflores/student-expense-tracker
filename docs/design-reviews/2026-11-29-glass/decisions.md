# Design panel decisions: rounded glass UI (2026-11-29)

Tick **one** box per item. Nothing in the app changes until you finish. Then run `/design-panel apply 2026-11-29-glass`, which applies only the items marked Approve. You review that change before anything else happens.

- **Full critic reports, word for word:** [raw/](raw/), one file per specialist.
- **Merged summary and scoreboard:** [report.md](report.md).
- **Screenshots and measurements the critics saw:** [shots/](shots/), [contrast.txt](contrast.txt), [behaviour-checks.txt](behaviour-checks.txt).

The **Verified** line records what I checked myself, separately from what the critics claimed. **From** cites `critic #finding`, matching the numbered rows in each raw file.

---

## A. Consensus decisions (2 or more critics)

### A1. Fix the square "+ Add a bill" button in mobile view
- **From:** all 8 (anthropic #1, emil #2, impeccable #1, ibelick #1, brand-ref #1, uiux-pro-max #1, taste #1, vercel n/a).
- **Verified:** visible in `shots/light-mobile-income-setup.png`. In the code, `makeButton` calls `asControl`, which fixes the height at 32. `applyControlHeight()` only runs when the view switches, and the sheet is built later. The QSS radius is 22 (half of 44), which is more than half of 32, so Qt draws square corners. This is a build bug of mine.
- **Change:** make `asControl` controls built while mobile view is on use the current height. Concretely, `showIncomeSetup` gives `addAnother` the height `height`. As a guard, `GlassSheet::exec()` runs a pass that sets every `control` widget in the panel to the current height. Then re-shoot the 390px views.
- [x] Approve  [ ] Reject — Note: decided by Claude (delegated by Huy, 2026-11-30). Real build bug; all 8 critics agree.

### A2. Remove the dark band at the right edge of the mobile backdrop
- **From:** 3 (anthropic #2, impeccable #4, taste #6).
- **Verified:** pixel columns of every light mobile sheet shot fall from about 180 to 82 over the last 30px on the right only. This happens over pages with no scrollbar (Transactions, Spending) too, so it is **not** the blurred scrollbar Impeccable blamed. It is an edge artifact in `frostedSnapshot`: the blur pulls in the empty area past the image's right edge. Desktop and the other edges are clean.
- **Change:** before blurring, pad the small image by copying its edge pixels outward by twice the blur radius, then crop back. Re-measure the edge columns. They should stay within about 5 of the neighbouring pixels.
- [x] Approve  [ ] Reject — Note: decided by Claude (delegated by Huy, 2026-11-30). Verified artifact in my blur code.

### A3. Replace the black focus ring on the primary button
- **From:** 5 (anthropic #3, impeccable #3, brand-ref #4, taste #5, uiux-pro-max #4 says keep it).
- **Verified:** `BudgetView.cpp:1166` sets `QPushButton[primary="true"]:focus { border: 2px solid palette(text); }`. It shows every time a conflict sheet opens, because the default button takes focus.
- **Limit:** QSS cannot draw a ring with a gap (an offset outline). An accent ring on an accent fill would be invisible, which is why I used black.
- **Option 1 (recommended):** use a 2px ring in the sheet or window colour inside a 1px accent outer edge. That needs `GlassSheet`'s panel to paint the ring for focused primary buttons, or a small `QProxyStyle` focus frame. Check: the ring contrast is 3:1 or better against both the fill and the sheet.
- **Option 2:** use a 2px `accent.darker(160)` ring. It is simpler, but measure it first, because it may fall under 3:1 against the fill.
- **Option 3:** keep black and record it as a documented exception to A9.
- [ ] Approve option 1  [x] Approve option 2  [ ] Keep (option 3)  [ ] Reject — Note: decided by Claude (delegated by Huy, 2026-11-30). Option 2 variant: a 2px **white** ring inside the capsule edge, because QSS can't paint option 1's gap ring, and darker(160) is too close to the fill. The ring pixels change from blue to white, which should be 3:1 or better against the fill. Measure it before shipping.

### A4. Make the mobile bottom-nav selection a true capsule
- **From:** 3 (brand-ref #3, uiux-pro-max #6, taste A3/A5 compliance).
- **Verified:** the tab is 62px tall with 3px margins, so the button is 56px. Its radius is 16, which gives a rounded rectangle (`shots/light-mobile-page-dashboard.png`).
- **Change:** set the radius to 28 (half of 56) on `QToolButton[navButton]`. This also brings it onto the brief's scale (A3, A4).
- [x] Approve  [ ] Reject — Note: decided by Claude (delegated by Huy, 2026-11-30). Makes the tab a true capsule, as A4 requires.

### A5. Put the income-setup error next to its field and link it
- **From:** 3 (vercel #2, uiux-pro-max #3, ibelick #2).
- **Verified:** one `error` label sits under "+ Add a bill" (`BudgetView.cpp:1581`). The field gets focus but has no `accessibleDescription` and no invalid style.
- **Change:**
  - On a failed Save, move the error label directly under the field that failed.
  - Set that field's `accessibleDescription` to the error text, and give it an `invalid="true"` property with a 2px `%2` (error colour) border.
  - Clear all of this on the next edit.
- [x] Approve  [ ] Reject — Note: decided by Claude (delegated by Huy, 2026-11-30). Done together with B3, so the error lands under the right field.

### A6. Keep dates on one line
- **From:** 2 (impeccable #6, taste #4).
- **Verified:** `shots/light-desktop-budget-conflict.png` wraps "Dec / 19, 2026", and `shots/dark-mobile-delete-confirm.png` wraps "29, / 2026?".
- **Change:** join the date parts with U+00A0 (a non-breaking space) where the controller formats them into messages. This touches the date format in `BudgetController`. It is a text-only change, and the controller tests that compare message text get the same update.
- [x] Approve  [ ] Reject — Note: decided by Claude (delegated by Huy, 2026-11-30). Only in sentence messages (conflict and delete). Dates in tables and rows keep normal spaces so the existing text tests still match.

### A7. Cut the per-frame drawing work of the sheet animation
- **From:** 2 (emil #3, ibelick #3).
- **Verified:** partly. In the code, every frame calls `place()`, which repeats `heightForWidth` and `setGeometry` and repaints the whole backdrop, re-scaling the snapshot. The measured close of about 175ms includes my 5ms polling and one frame, so I can't show a real slowdown from it.
- **Change:**
  - In `capture()`, scale the snapshot to the window size once, into a `QPixmap`.
  - Work out the sheet size once per open and use only `move()` per frame.
  - Repaint only the old and new sheet areas.
- [x] Approve  [ ] Reject — Note: decided by Claude (delegated by Huy, 2026-11-30). Internal only; the behaviour checks guard it.

### A8. Round the ends of the 4px progress bars
- **From:** 2 (brand-ref #2, uiux-pro-max A3 compliance).
- **Verified:** `makeSpendingProgress(..., 4)` at `BudgetView.cpp:718` uses the shared `border-radius: 3px`. 3 is more than half of 4, so Qt draws square ends (dashboard category bars).
- **Change:** give the 4px bars a `slim="true"` property with `border-radius: 2px` on the bar and its chunk. The 6px overall bar keeps 3px.
- [x] Approve  [ ] Reject — Note: decided by Claude (delegated by Huy, 2026-11-30). Small and on-brief.

## B. Single-critic findings

| ID | From | Finding | Change | Decision |
|---|---|---|---|---|
| B1 | emil #1 | Under Reduce Motion the sheet has no fade at all | Keep the 200/150ms opacity fade when Reduce Motion is on; drop only the 8px rise (see C2) | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Apple's own Reduce Motion keeps crossfades.) |
| B2 | vercel #3 | The sheet has no scroll area, so many bills get squashed in a 720px window | Wrap `content_` in a `QScrollArea`; keep the buttons fixed below it | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Real overflow risk with many bills.) |
| B3 | vercel #1 | Focus goes to the first bill with an amount, not the invalid one | Have `saveIncomePlan` report which field failed, and focus that field | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Needed so A5 puts the error under the right field.) |
| B4 | vercel #5 | VoiceOver hears neither a dialog role nor a heading | A small `QAccessibleInterface` giving the panel `Dialog` and the title `Heading` | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): A custom QAccessibleInterface is outsized for now; revisit if VoiceOver testing shows a gap.) |
| B5 | vercel #6 | Amount fields accept any text | `QRegularExpressionValidator` for money and `ImhFormattedNumbersOnly` | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): The model already validates, and a validator would block typing mid-edit.) |
| B6 | vercel #10 | The error announcement is `Assertive` | Use `Polite`, since focus already moves | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Focus already moves.) |
| B7 | vercel #8 | Straight apostrophe in "what's" | Use the curly ’ | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Typography detail.) |
| B8 | vercel #9 | Generic "Delete" and "Save" labels | Use "Delete expense" or "Delete budget", and "Save income & bills" (sentence case) | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): The delete sheet doesn't know the item kind; the message already names it.) |
| B9 | vercel #7 | Placeholders with no example | Use "e.g. Rent" for the bill name. Skip the ellipsis, which is a web convention | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Only for the empty row the student adds.) |
| B10 | ibelick #4 | Income setup never sets an escape button | `sheet.setEscapeButton(skip)` | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Consistent escape handling.) |
| B11 | uiux-pro-max #2 | Bill amounts have only a placeholder as their label | A muted "Per month" caption above the amount column | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Labels the amount column.) |
| B12 | uiux-pro-max #5 | Every × is named "Remove bill", and focus is lost after removing one | Name each "Remove <bill>", and move focus to the next row or "+ Add a bill" | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): Screen reader names and no lost focus.) |
| B13 | taste #3 | Reading text (intro, bills hint) is muted grey | Make those labels ink; keep muted for meta such as dates and labels | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): Apple uses secondary grey for explanatory text, and it measures 4.95:1 or better.) |
| B14 | impeccable #2 | × and + are text glyphs, unlike the drawn nav icons | Drawn x-mark and plus icons at the nav's stroke weight | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): Needs new icon assets; a follow-up.) |
| B15 | impeccable #5 | "Expense saved." stays on screen forever | Fade it out after about 4s. The text stays readable by VoiceOver while it shows | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): The status line also carries errors; fading could hide them.) |
| B16 | impeccable (quieter note) | Category names use the accent colour and compete with the actions | Use the ink colour for category names; keep the accent for actions | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): Category names are clickable, so the accent colour is correct.) |
| B17 | brand-ref #5 | Two blues: the accent and a hard-coded link blue | Derive the link blue from the accent, keeping 4.5:1 | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): The link blue is tuned for 4.5:1, and the system accent may not be.) |
| B18 | brand-ref B5 compliance | The dark nav is #2a2a2c; the brief said #272729 | Give the nav its own token, #272729 | [x] Approve [ ] Reject (decided by Claude (delegated by Huy, 2026-11-30): The brief asked for it.) |
| B19 | brand-ref #6 | Primary label weight 600; Apple's pill text is 400 | Keep 600 (brief B7 heads use 600). Changing it is optional | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): Keep 600, per brief B7.) |
| B20 | anthropic #5 | "Ends Dec 19 · $3.84/day" uses a middle dot | Use "Ends Dec 19, $3.84 a day" | [ ] Approve [x] Reject (decided by Claude (delegated by Huy, 2026-11-30): The middle dot is common in Apple's own UI.) |

## C. Disagreements

| ID | Question | Positions | My recommendation | Decision |
|---|---|---|---|---|
| C1 | How strong should the glass be? | Anthropic #4: light mode looks like a solid grey card, so lower the tint to about 0.16 and raise saturation to 1.6–1.8. Taste #2: in dark mode the saturated blue smear competes with the sheet, so lower saturation. | **Do both, per mode.** Light: tint 0.18, saturation 1.6. Dark: saturation 1.1, tint unchanged. Then re-run `contrast.txt`; the floor stays 4.5:1. | Approved: light tint 0.18 and saturation 1.6; dark saturation 1.1. Re-measure contrast. (decided by Claude (delegated by Huy, 2026-11-30)) |
| C2 | What should Reduce Motion do? | Emil #1: keep the fade, drop the movement. Vercel: "no fade" already counts as meeting it. The brief allowed either. | **Fade only (B1).** Apple's own Reduce Motion replaces motion with a crossfade instead of removing it. | Approved: fade only (B1). (decided by Claude (delegated by Huy, 2026-11-30)) |
| C3 | The primary focus ring | Change it (anthropic, impeccable, brand-ref, taste) or keep it and document it (uiux-pro-max) | **Option 1 in A3.** If that proves too fiddly in Qt, fall back to option 3 and record the exception. | Approved: A3 option 2 (white inner ring). (decided by Claude (delegated by Huy, 2026-11-30)) |

## D. Conflicts with project rules (Keep is the default)

| ID | Critic source | Project rule | Default | Decision |
|---|---|---|---|---|
| D1 | vercel: warn before throwing away unsaved changes | A8: Escape and a scrim click always cancel | Keep A8. A softer option: on income setup only, a scrim click does nothing once a field has been edited, and Escape still cancels | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |
| D2 | anthropic: avoid default typefaces | E2: system font | Keep | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |
| D3 | impeccable and anthropic: avoid the hero-metric layout | B3: one hero figure per page | Keep | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |
| D4 | brand-ref: Apple uses no shadows on chrome | D3: light-mode sheet shadow | Keep | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |
| D5 | taste: warns about glass | E1 and A2: one glass surface allowed | Keep | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |
| D6 | ibelick: no custom easing | D2: Emil bezier | Keep | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |
| D7 | emil: a bottom sheet slides in from its full height | A7: at most an 8px rise | Keep | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |
| D8 | uiux-pro-max: exit at 60–70% of entry; springs | D2: 200/150ms bezier | Keep | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |
| D9 | vercel: Title Case | The app's sentence case | Keep | [x] Keep rule [ ] Change rule (decided by Claude (delegated by Huy, 2026-11-30)) |

## E. What already works (don't touch)

- **The backdrop:** one blurred snapshot behind each sheet, flat fills, no glows (impeccable, taste, emil, uiux-pro-max).
- **Motion:** one ease-out bezier, 200ms in and 150ms out, an 8px rise, a close that reverses from wherever the sheet is, and no page or hover animation (emil, anthropic, vercel, ibelick).
- **Behaviour:** Delete defaults to Cancel. Focus is trapped and then restored. Escape and a scrim click cancel. All 27 checks pass in 4 modes (vercel, ibelick, uiux-pro-max, impeccable).
- **Contrast:** at worst 4.95:1 on the composited sheet (all).
- **Apple tokens on the sheet,** continuous corners, and a top-corners-only bottom sheet (brand-ref, impeccable, taste).
- **Copy:** plain wording that names the action, sentence case, and no eyebrows or monospace labels (anthropic, taste).

## F. Brief compliance

Every approved item in [brief.md](../../design-briefs/rounded-glass-ui/brief.md). The evidence comes from my own checks plus the critics' compliance tables.

| Brief ID | Status | Evidence |
|---|---|---|
| A1 Blurred, tinted backdrop | Met | One `QGraphicsBlurEffect` in `GlassSheet.cpp`, snapshot only; no readable text behind in any sheet shot |
| A2 Translucency with readable text | Met | 88% sheet; worst composited contrast 4.95:1 (`contrast.txt`) |
| A3 One radius scale | Partly | 10/14/20 and capsules are in use, but the bottom nav uses 16 on 56px (A4 above) and the 4px bars use 3 (A8 above) |
| A4 Capsule = half height | Partly | "+ Add a bill" is square in mobile view (A1 above); the bottom-nav selection is not a capsule (A4 above) |
| A5 Selected nav is a filled capsule | Partly | Desktop sidebar: met. Mobile bottom bar: rounded rectangle (A4 above) |
| A6 In-window sheet helper | Met | All three call sites use `GlassSheet`; no native dialog window opens |
| A7 Motion only on open and close | Met | Opacity plus an 8px rise; nothing animates on page switch |
| A8 Keyboard and exit paths | Met | 27 of 27 checks in 4 modes, including the mid-open close and the focus trap |
| A9 Visible focus rings | Partly | Accent rings everywhere except the primary button, which is black (A3 above) |
| A10 Reduce Motion and Reduce Transparency | Partly | Code paths exist and are read on each open. **Not tested** with the real macOS settings. Emil prefers fade-only (B1) |
| A11 System accent and font, no Claude colours | Met | No cream, terracotta or serif in any shot |
| A12 No shadows at rest | Met | The only shadow is painted under the sheet, in light mode |
| A13 Tabular figures | Met | `setFeature("tnum")` on the body font |
| A14 No gradients or glows | Met | 0 `qlineargradient` |
| B1 `:pressed` everywhere | Met | 7 `:pressed` rules cover every button kind |
| B2 44px controls in mobile view | Partly | Sheet buttons and fields are 44px; "+ Add a bill" is 32px (A1 above) |
| B3 Type scale | Met | Only 13, 15, 20 and 34pt; nothing under 13pt |
| B4 Fewer outlines | Met | Outlines remain on fields and buttons only |
| B5 Apple neutrals | Partly | Ground and cards match; the dark nav is #2a2a2c instead of #272729 (B18) |
| B6 Full-bleed regions square | Met | Sidebar, bottom bar and content have no radius |
| B7 No bold, 500 or 700 weights | Met | 0 matches; DemiBold or 600 only |
| B8 Dialog spacing 24/12/8 | Met | `kMargin` 24, `kSpacing` 12, bill rows 8 |
| B9 Error focus and announcement | Partly | Focus moves and the error is announced, but focus can pick the wrong bill (B3), the error isn't inline (A5 above), and VoiceOver was **not tested** |
| B10 Bottom sheet in mobile view | Met | `shots/*-mobile-*` sheets round only their top corners |
| C1 No text directly on glass | Met | Text sits on the 88% sheet; 4.95:1 worst |
| C2 No live blur | Met | Blur runs once per open |
| C3 No floating blurred nav | Met | Plain full-width bar |
| C4 No `InQuad` or ease-in | Met | Bezier spline only |
| C5 No copying the inspiration | Met | No Spotlight layout and no Claude marks |
| D1 Radius values | Partly | As A3 |
| D2 200/150ms, bezier, 8px rise | Met | Constants in `GlassSheet.cpp`; the close measured about 175ms including my 5ms polling |
| D3 Light-only sheet shadow | Met | Painted by the backdrop in light mode; dark mode uses the rim |
| D4 Sheet at 88% | Met | `kMinTextSurfaceAlpha` |
| D5 Capsule buttons, 10px inputs | Partly | Inputs are 10px; one button is square (A1 above) |
| D6 Child panel inside the window | Met | `GlassSheet` panel is a child of the backdrop |
| E1 Solid-surface rule overridden on this branch | Met | The original comment is kept, with the override comment beneath it |
| E2 System font | Met | No `font-family` set |
| E3 As close as Qt allows | Partly | Continuous corners and real translucency are in; the mobile edge band (A2 above) and the subdued light glass (C1) remain |

---

## Applied (2026-11-30, decided by Claude on Huy's delegation)

Each approved item is listed below with what changed and how it was verified. "Driver" means the in-process checks in [after-behaviour-checks.txt](after-behaviour-checks.txt): 34 checks in each of light and dark, desktop and mobile, and all of them pass. Compare [before-shots/](before-shots/) with [after-shots/](after-shots/), and see the full code change in [changes.diff](changes.diff).

| Item | What changed | Verified |
|---|---|---|
| A1 | `applyControlHeight(QWidget *root)` now runs on the sheet panel before it opens, so controls built inside it get the current height. | Driver: "+ Add a bill is 44px tall (want 44)" in mobile view and 32px on desktop. Screenshot shows a capsule. |
| A2 | `edgeExtended()` repeats the edge pixels of the small snapshot by 3× the blur radius before blurring, and the old inset crop is gone. | The right-edge brightness spread on light mobile sheets is now 0–11, down from 98 before. |
| A3 | Option 2 variant: the primary button's focus ring is 2px `#ffffff`. | Measured 5.08:1 against the fill (#0a60ff); the old black ring was 4.13:1. The ring reads lighter in `after-shots/light-desktop-budget-conflict.png`. |
| A4 | Bottom-nav radius goes from 16 to 28, half of the 56px tab. | `after-shots/*-mobile-page-*.png` |
| A5 + B3 | `saveIncomePlan` takes an optional `IncomeFieldError*`. The view moves the error label under that field, marks it `invalid` (2px error border), sets its accessible description, and clears both on the next edit. | New unit test "a failed save says which field to fix" passes. Driver: "the invalid field is marked" and "the error sits right under its field". |
| A6 | Changed from the plan: the view's `keepDatesTogether()` joins date parts with U+00A0 before showing conflict and delete messages, so the controller and its message tests are unchanged. | `after-shots/light-desktop-budget-conflict.png` keeps "Dec 20, 2026" on one line. |
| A7 | The snapshot is scaled to the window once, into a `QPixmap`. The sheet is measured once in `place()`, each frame only calls `move()`, and the backdrop repaints just the sheet and shadow area. | Driver: the close fade measures about 175ms, with no change in behaviour. |
| A8 | Progress bars under 6px get `slim="true"` and a 2px radius. | `after-shots/*-page-dashboard.png` |
| B1 / C2 | Reduce Motion now keeps the 200/150ms fade and drops only the 8px rise. | Code path only. **Not tested** with the real macOS setting. |
| B2 | The sheet content sits in a `QScrollArea` sized to its content, and it shrinks only when the sheet would leave the window. The buttons stay outside it. The content widget's layout requests now re-place the sheet. | Driver: "a short form does not scroll when the window has room", "the long bill list scrolls", "Save stays visible below the scrolling list". See `after-shots/*-income-setup-long.png`. |
| B6 | The error announcement is now `Polite`. | Code. VoiceOver **not tested**. |
| B7 | "what's" becomes "what’s" (2 strings). | Screenshots. |
| B9 | The bill-name placeholder is "Bill name, e.g. Rent". | Visible on new rows in `*-income-setup-long.png`. |
| B10 | `sheet.setEscapeButton(skip)` in income setup. | Driver: Escape still records the skip on first run. |
| B11 | A muted "Per month" caption above the amount column. | Screenshots. |
| B12 | Each × is named "Remove <bill>". After a removal, focus moves to the next row, the previous row, or "+ Add a bill". | Code. The removal focus path is not covered by the driver. |
| B18 | The nav has its own token, `%17`: #272729 in dark mode and #ffffff in light. | `after-shots/dark-*-page-*.png` |
| C1 | Light tint 0.18 and saturation 1.6; dark saturation 1.1. | Re-measured: the worst sheet text contrast is now **5.13:1**, up from 4.95 ([after-contrast.txt](after-contrast.txt)). |

Rejected items (B4, B5, B8, B13–B17, B19, B20) and every section D rule were left unchanged.

**To revert the app code** to before this apply:

```bash
git checkout e9d7243 -- src tests
```

This restores `src/` and `tests/` to the commit before this apply.
