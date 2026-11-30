# Rounded glass UI

## Original Request

> I want the design to be the style of apple/claude, I think apple pioneer this style or I might be wrong or it has a name, but every thing is round edge not sharp edge, opening something make the background opaque which create a smooth feeling unlike a block of color I want to implement this. Is this saved within any design repo/skill already or can I create one? I want this to be implemented to the app locally and push to huy ui branch

Follow-ups on 2026-11-29:

- "I approve everything from A-C and agree and approve your recommendation for D."
- "override surface are kept solid so text are readable, text can still be readable if surface are not solid, it depends on the choice of color. don't change it but override that rule for this branch"
- "font use apple font is fine"
- "e3: do the best possible thing to closely replicate the design with what is possible in qt."
- "Yes, write the plan"

**Source of truth:** [docs/design-briefs/rounded-glass-ui/brief.md](../design-briefs/rounded-glass-ui/brief.md). Every item ticked there is a requirement. This plan only decides how to build it. If the plan and the brief disagree, the brief wins.

## Goal

When a student opens a dialog, the app steps back instead of being covered by a flat grey block. The window behind blurs, gains a little colour and dims. A frosted sheet with Apple-style continuous corners fades and rises into place, and its text stays readable. The rest of the app gets quieter and rounder: one radius scale, capsule buttons, a capsule for the selected tab, fewer outlines, fewer type sizes, and Apple's neutral greys.

Done means:

- All three dialogs open as an in-window sheet over a blurred, tinted snapshot: budget conflict, delete confirmation, and income setup. No native dialog window appears.
- They behave exactly as before. The same buttons give the same results, Cancel is still the default on Delete, and Escape still cancels. A click on the scrim also cancels.
- Text on every translucent surface measures 4.5:1 or better against the composited pixels, in light and dark mode.
- With macOS Reduce Motion on, sheets appear without moving. With Reduce Transparency on, the backdrop is a solid scrim with no blur.
- `ctest` passes and the app builds. Screenshots of each sheet and page, in light, dark, desktop and 390px mobile view, are saved under `docs/design-reviews/2026-11-29-glass/`.
- The work is pushed to `huy/ui-navigation`.

## Design

### Sheet helper: `src/GlassSheet.h/.cpp` (new, app target only)

There are two widgets, both children of the `BudgetView` window. They are not top-level windows, so QSS styles them, they move with the window, and they fit the 390px view.

**`GlassBackdrop`** (brief A1, A10, D6)

- On `open()`, it captures `window->grab()` before anything is disabled.
- It downscales the capture to 1/4 with `Qt::SmoothTransformation`.
- It blurs it once with `QGraphicsBlurEffect` (radius 7, `QualityHint`) by rendering a `QGraphicsPixmapItem` through a `QGraphicsScene` into a `QImage`.
- It raises saturation by 1.4× on the small image. This is the Qt stand-in for Apple's `saturate(180%)`, toned down because the tint already adds depth.
- It caches the result. `paintEvent` stretches the cached image to `rect()` with smooth scaling, then fills the tint: `rgba(0,0,0,0.22)` in light mode and `rgba(0,0,0,0.42)` in dark mode.
- It never re-blurs while open. On resize it rescales the cached image. The mobile and desktop view actions are disabled while a sheet is open, so the window size only changes if the user drags it.
- When Reduce Transparency is on, it skips the blur and paints a solid `rgba(0,0,0,0.5)` scrim.
- A mouse press on the backdrop outside the sheet calls `reject()`.

**`GlassSheet`** (A2, A6, A7, A8, D1, D3, D4, B10, E3)

- **Shape.** `paintEvent` draws a continuous-corner path from `GlassMath::continuousRect()`, antialiased, with a 20px nominal radius.
- **Fill.** `rgba(250,250,252,0.88)` in light mode and `rgba(42,42,44,0.88)` in dark mode. A 1px rim is drawn on the same path: `rgba(0,0,0,0.08)` light, `rgba(255,255,255,0.10)` dark.
- **Shadow.** Light mode only, on a transparent wrapper widget because a widget takes only one graphics effect: `QGraphicsDropShadowEffect` with offset (0,8), blur 32 and `rgba(0,0,0,0.18)`.
- **Layout.** Content margins 24, spacing 12 (B8).
- **Position.** Desktop: centred, width 460. Mobile view: a bottom sheet spanning the full window width, with only the top corners rounded (B10).
- **API.** It mirrors what the call sites use today, so their logic doesn't change:
  ```cpp
  GlassSheet sheet(window, title);
  sheet.setText(message);                    // or sheet.contentLayout()->addWidget(...)
  QPushButton *b = sheet.addButton(text, GlassSheet::Accept | Action | Reject | Destructive);
  sheet.setDefaultButton(b); sheet.setEscapeButton(cancel);
  QAbstractButton *clicked = sheet.exec();   // nullptr = Escape or scrim
  sheet.accept(); sheet.reject();            // for the income form
  int sheet.result();                        // Accepted / Rejected, like QDialog
  ```
- **`exec()`.**
  1. Records the currently focused widget.
  2. Opens the backdrop.
  3. Disables the page content and the nav widgets. This is the focus trap: Tab can't reach anything behind the sheet, and the disabled look doesn't show because the backdrop is a snapshot.
  4. Disables the view-switch actions.
  5. Plays the open animation, moves focus to the default button or the first field, and runs a local `QEventLoop`.
  6. When the loop ends, it plays the close animation, re-enables everything, removes the backdrop, and restores focus to the recorded widget.
- **Keys.** Escape clicks the escape button if there is one, otherwise it rejects. Enter or Return clicks the default button.
- **Accessibility.** `setAccessibleName(title)` on the sheet, and `setAccessibleDescription(message)` when there is body text.
- **Motion** (A7, D2).
  - One `QVariantAnimation` drives progress from 0 to 1. Each frame sets the backdrop's and sheet's `QGraphicsOpacityEffect` opacity and the sheet's y (8px rise).
  - Opening takes 200ms on `QEasingCurve::BezierSpline` with `addCubicBezierSegment({0.23,1},{0.32,1},{1,1})`. Closing takes 150ms on the same curve, played in reverse from the current progress value. A close during the open animation starts from wherever the sheet is (A8).
  - With Reduce Motion on, there is no rise and the duration is 0.
  - **Constraint:** a widget can hold only one `QGraphicsEffect`. The sheet's opacity goes on the wrapper that also carries the shadow. If the two clash, fade with `setWindowOpacity` instead. This is checked in step 5.

### Pure helpers: `src/GlassMath.h/.cpp` (new, Qt6::Core only, unit-tested)

- `struct Rgb { int r, g, b; }`
- `double contrastRatio(Rgb, Rgb)`: the WCAG 2 formula.
- `Rgb composite(Rgb fg, double alpha, Rgb bg)`: blends a translucent colour over a background.
- `QVector<QPointF> continuousCorner(...)` and `QVector<QPointF> continuousRect(QRectF, qreal radius, CornerMask)`.
  - These build a superellipse corner with exponent n = 4.5, starting 1.28 × radius from the corner, which approximates Apple's continuous corner.
  - Each corner gets 24 points.
  - `CornerMask` makes the bottom sheet's top-only rounding possible.
  - `GlassSheet` turns the points into a `QPainterPath`.

### Platform settings: `src/AccessibilityPrefs.h`, `src/AccessibilityPrefs_mac.mm`, `src/AccessibilityPrefs_other.cpp` (new)

- `bool reduceMotion()` and `bool reduceTransparency()`.
- On macOS they read `NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion` and `accessibilityDisplayShouldReduceTransparency`.
- Elsewhere they return `false`.
- They are read fresh on each `exec()`, so changing the setting while the app runs takes effect on the next sheet.

### Stylesheet and widgets: `src/BudgetView.cpp`

**Tokens.** Values in `.arg()` change as follows (B5):
- `%10` page ground: light `#f5f5f7`, dark `#252527`.
- `%12` cards and nav: light `#ffffff`, dark `#2a2a2c`.
- Body ink: light `#1d1d1f`. It is applied with `QPalette::WindowText` and `Text` when the palette is light.
- `%3` hairline: light `#e0e0e0`, dark `rgba(255,255,255,0.08)`.
- Muted `%1` stays `#5b6169` / `#afb3ba` (brand-ref R6). Computed on the new grounds: 5.74:1 on #f5f5f7, 7.27:1 on #252527 and 6.81:1 on #2a2a2c. Step 2 locks these in as tests.

**Radii** (A3, A4, D1, D5):

| Element | Today | New |
|---|---|---|
| Fields: amount `QLineEdit`, `QComboBox`, `QDateEdit`, `quickExpenseAmount` | 6 / 5 | 10 |
| Cards: `balanceCard`, `quickExpenseAmountCard`, `pageCard`, `QGroupBox` | 9 | 14 |
| `QTableWidget` | 6 | 14 |
| `QPushButton`, all variants | 6 | Capsule. Fixed height 32 on desktop and 44 in mobile view (B2), radius 16 / 22 |
| `navButton` (sidebar, 40px) | 8 | 20 |
| Bottom-nav `QToolButton` selected pill | — | Fixed height 32 inside the tab, radius 16 |
| `homeSpendingProgress` and its chunk | 2 | Fixed height 6, radius 3 |
| Sheet | native | 20, continuous (GlassSheet) |

Capsule heights come from one place, a `kControlHeight` constant read by `makeButton`, `makeField`, and the `setFixedHeight(32)` calls at lines 201, 208, 1010 and 1476. `setMobileView` re-applies them. The QSS radius is set with the same constant through `.arg()`, so the height and radius can't drift apart.

**Other style changes:**
- **Nav** (A5): the selected tab gets a `:checked` filled capsule in `%11`. Delete `border-top` at lines 1154–1156. Add `:pressed` to nav buttons (B1): fill `%11` darkened 8%.
- **Pressed states everywhere** (B1): every button selector without a `:pressed` style gets one.
- **Focus** (A9): every rounded selector keeps or gains a `:focus` rule with a 2px `%4` border. Fixed-height capsules use `padding` so the 2px border doesn't change their size.
- **Outlines** (B4): remove `border: 1px solid %3` from `QGroupBox` and `QTableWidget`. They separate by fill (`%12` on `%10`). Keep the field outlines, which need an edge for input, and the row dividers.
- **Full-bleed regions** (B6): `sideNav`, `bottomNav` and `content` stay square, with no radius.
- **Weights** (B7): `homeBudgetLink` goes from `bold` to `600`. `makeLabel(..., bold=true)` uses `QFont::DemiBold` instead of `Bold`.
- **Type scale** (B3): five sizes at most, nothing under 13pt.

  | Today | New |
  |---|---|
  | 10, 11, 12 | 13 |
  | 14, 15 | 15 |
  | 20 | 20 |
  | 26, 38 | 34 |

  The `dateFont` minimum (line 79) becomes 13. Each page keeps one 34pt figure: Dashboard remaining, Recurring income.
- **Tabular figures** (A13): `font.setFeature(QFont::Tag("tnum"), 1)` on every amount label and on the tables' fonts.
- **Font** (E2): the system font, SF Pro on macOS. No `font-family` is set.
- **Colours** (A11): no new accent, no cream, no terracotta.
- **Gradients** (A14): none.
- **Comment** (E1): leave the line 1082 comment's wording alone. Add a second comment after it: `// On this branch, translucent surfaces are allowed when text stays at 4.5:1 (docs/design-briefs/rounded-glass-ui/brief.md A2).`

**Call sites:**
- `showBudgetConflict` (line 1397) and `showDeleteConfirmation` (line 1428) swap `QMessageBox box(this)` for `GlassSheet`. The rest of each function stays the same.
- `showIncomeSetup` (line 1450) moves its form into `sheet.contentLayout()`. `dialog.accept()` becomes `sheet.accept()` and `QDialog::Rejected` becomes `GlassSheet::Rejected`. `fitHeightToWidth(&dialog)` is replaced by the sheet's own `heightForWidth` sizing.
- Income-setup errors (B9): when Save fails, focus the first invalid field. Send a `QAccessibleAnnouncementEvent` with the error text (Qt 6.8 or later; this machine has 6.12).

### How the Avoid list (brief C) is covered

| ID | Covered by |
|---|---|
| C1 | A2's 88% floor and the composited-contrast check in step 8 |
| C2 | The blur runs once in `GlassBackdrop::open()`, and step 7's grep finds exactly one `QGraphicsBlurEffect` |
| C3 | The nav stays a full-bleed, solid bar (B6), with a capsule only on the selected tab |
| C4 | The Emil bezier is used for both directions, never `InQuad` or ease-in |
| C5 | No inspiration layout, marks or wordmarks are used. Only the principles in the brief |

## Files

| File | Change |
| --- | --- |
| `src/GlassSheet.h/.cpp` | New. `GlassBackdrop` and `GlassSheet`. |
| `src/GlassMath.h/.cpp` | New. Contrast, compositing, continuous-corner points (Qt6::Core only). |
| `src/AccessibilityPrefs.h`, `src/AccessibilityPrefs_mac.mm`, `src/AccessibilityPrefs_other.cpp` | New. Reduce Motion and Reduce Transparency. |
| `src/BudgetView.h/.cpp` | Stylesheet tokens, radii, type scale, nav capsules, pressed and focus states, outlines, tabular figures, the three dialogs moved to `GlassSheet`, error focus and announcement. |
| `CMakeLists.txt` | Add the new sources to `app`. On Apple: `enable_language(OBJCXX)`, the `.mm` file, and `-framework AppKit`. Add `GlassMath.cpp` to `test_build`. |
| `tests/test_glass_math.cpp` | New. Contrast numbers from the brief, compositing, and corner shape. |
| `README.md` | One line under Navigation about the sheets, the frosted backdrop, and Reduce Motion and Reduce Transparency support. |
| `docs/design-briefs/rounded-glass-ui/**` | Commit the approved brief, inspiration, and raw critic briefs on the branch. |
| `docs/plans/rounded-glass-ui.md` | This plan. |

`BudgetModel`, `BudgetStore` and `BudgetController` do not change. The layering test should still pass untouched.

## Steps

Each step lands only when its check passes.

1. [x] **Get a working copy of `huy/ui-navigation`.** It is checked out in another session's worktree (see Open Question 1). Copy in this plan and the `docs/design-briefs/rounded-glass-ui/` folder. Check: `git status` shows only those docs. `cmake --build build && ctest` passes before any code changes, which gives the baseline.
   - **Build note:** Built in the existing `huy/ui-navigation` worktree (Huy's choice, 2026-11-29). It was clean and level with origin. The baseline build and `ctest` passed.
2. [x] **`GlassMath` tests first, then `GlassMath`.**
   - Contrast: 4.57 for #5b6169 over 0.88 light on black, and 4.62 for #afb3ba over 0.88 dark on white. Both must be 4.5 or more. At 0.80 the same pairs give 3.74 and 3.54, which must be less than 4.5.
   - Muted text on the new grounds: #5b6169 on #f5f5f7, and #afb3ba on #252527 and on #2a2a2c, all 4.5 or more.
   - Corner points stay inside the rect, are symmetric, and start 1.28 × radius from the corner. A top-only mask leaves the bottom corners square.

   Check: the new tests fail before the implementation and pass after it. All of `ctest` passes.
   - **Build note:** 10 GlassMath test cases. They failed at link time before the code existed, then passed. A screenshot later caught a corner bug the first tests missed (the outline doubled back), so a new monotonic-corner test was added. It failed first, then passed after the fix.
3. [x] **`AccessibilityPrefs` and CMake.** Check: the build passes on macOS. A temporary `qDebug` shows both flags change when the macOS settings are toggled. Remove the `qDebug` before committing.
   - **Build note:** Builds with OBJCXX and AppKit. **Not verified:** the flags were not checked by toggling the real macOS Reduce Motion and Reduce Transparency settings.
4. [x] **`GlassBackdrop` and `GlassSheet`, with the delete confirmation moved first.** It is the smallest call site. Check, by hand:
   - Delete, then Cancel, Escape, a scrim click and Return on the default button all cancel.
   - Clicking Delete deletes.
   - Focus returns to the table.
   - Tab never leaves the sheet.
   - No backdrop is left after any exit: `findChildren<GlassBackdrop*>()` is empty, checked with a temporary debug shortcut that is removed afterwards.
   - **Build note:** Delete moved first. Return, Escape and scrim clicks cancel, Delete deletes, Tab stays in the sheet, and no backdrop is left. These are automated checks in `docs/design-reviews/2026-11-29-glass/behaviour-checks.txt`.
5. [x] **Motion and the single-effect constraint.** Wire the 200/150ms animation. Check:
   - Clicking Cancel within 100ms of opening reverses smoothly with no jump.
   - Reduce Motion on means no movement.
   - Reduce Transparency on means a solid scrim.
   - The light-mode shadow and the fade both render. If they clash, switch to `setWindowOpacity` and note it here.
   - **Build note:** Fixed a bug where the close animation ran for 1ms (re-arming the animation sent progress 0 first, so the duration became 150 × 0). The close now measures about 175ms. Escape during the open animation closes it. The opacity effect and drop shadow could not be nested (Qt painter warnings), so the backdrop now paints the light-mode shadow itself and the app has no QGraphicsDropShadowEffect.
6. [x] **Move the budget conflict and income setup to the sheet.** Check:
   - The conflict sheet: each of its three buttons gives the same controller call as before.
   - Income setup: on first run, Skip or Escape still records the skip, and Save with an invalid amount keeps the sheet open, focuses the field and announces the error (VoiceOver).
   - In the 390px view the sheet is a bottom sheet with only its top corners rounded.
   - **Build note:** Conflict sheet: Return gives Update existing budget and a scrim click gives Cancel. Income setup: an invalid amount keeps it open and focuses the field, Escape records the skip, and mobile view uses a bottom sheet. **Not verified:** the VoiceOver announcement.
7. [x] **Stylesheet, tokens, type, and controls.** Apply the Design section. Check:
   - `grep -o 'border-radius: [0-9]*px' src/BudgetView.cpp | sort -u` shows only 3, 10, 14, 16, 20 and 22.
   - `grep -c QGraphicsBlurEffect src/*.cpp` is 1.
   - `grep qlineargradient` finds 0 hits. `grep -E 'font-weight: (bold|500|700)'` finds 0 hits.
   - `grep -nE 'makeLabel\([^,]*, *(10|11|12|14|26|38)\b'` finds 0 hits.
   - Every button selector has a `:pressed` rule.
   - `QGraphicsDropShadowEffect` appears only in `GlassSheet.cpp`, so nothing at rest has a shadow (A12).
   - **Build note:** All the greps pass. Radii in use are 3, 10, 14, 16, 20 and the capsule radius. To stop sideways scrolling at 390px, the category pickers no longer reserve the longest name's width. Bottom-bar tabs grew to 62px so the 13pt labels aren't clipped.
8. [x] **Screenshots and measurements.**
   - Build, open the app, and capture each page and each sheet in light, dark, desktop and 390px view. Use `screencapture -l <window id>`, getting the window ID with `osascript`. Save them to `docs/design-reviews/2026-11-29-glass/shots/`.
   - Measure text contrast on the composited sheet pixels with a short Python script. Record the numbers here.
   - Check: every sheet text pair is 4.5:1 or better. No page scrolls sideways at 390px. Bottom-nav labels at 13pt fit four tabs in 390px; if they don't, see Risk 2.
   - **Build note:** Used an in-process driver (`QWidget::grab`) instead of `screencapture`, so no Screen Recording permission was needed. 32 screenshots and 27 checks in each of the four modes, all passing. The lowest measured sheet text contrast is 4.95:1 (`contrast.txt`). No horizontal scrolling on any page at 390px. The driver source is saved as `ui_shots_driver.cpp.txt`.
9. [x] **Design panel against the brief.** Run `/design-panel --brief docs/design-briefs/rounded-glass-ui/brief.md` on the screenshots. Check: section F lists every approved item as Met, or explains why it is Partly met.
   - **Build note:** Ran on 2026-11-29. The average score is 7.4/10. Section F of `docs/design-reviews/2026-11-29-glass/decisions.md` has 27 items Met and 11 Partly, with none Not met. Every critic found the same build bug: the square "+ Add a bill" button at 390px. The fixes wait for Huy's ticks in decisions.md.
10. [x] **README line, commit, and push.** Check: `ctest` passes, `git push origin huy/ui-navigation` succeeds, and `git log origin/huy/ui-navigation -1` shows the commit.

   - **Build note:** README line added. Committed and pushed in this step.
## Risks

1. **The focus trap uses disabling.** Disabling the content and nav while a sheet is open is simple and reliable, but VoiceOver may still list the disabled widgets as dimmed. If it does, also call `setAccessibleDescription`, or hide them from accessibility while the sheet is open. Step 4 covers this.
2. **The 13pt minimum in the 390px bottom nav.** "Transactions" at 13pt in a 97px-wide tab may not fit. If it doesn't, try two things in order: tighten the tab padding, then use the label "Activity". A label change is a copy change, so ask Huy first. Don't drop below 13pt.
3. **One graphics effect per widget.** The fade and the shadow need separate widgets, as handled in step 5.
4. **Snapshot blur.** Content behind the sheet doesn't move while it's open. Huy accepted this limit in E3.
5. **Other sessions.** `huy/ui-navigation` is checked out in another session's worktree. Two writers on one branch would conflict, which is Open Question 1.
6. **Team branches.** Teammates' branches that touch `BudgetView.cpp` will conflict with the stylesheet rewrite. Keep this branch's diff focused on the brief.

## Open Questions

1. **Where to build.** `huy/ui-navigation` is checked out in a worktree that belongs to another Claude session. It is clean and level with `origin`, so Git won't let this session check out the same branch. Pick one:
   - **(a) Recommended:** build in that worktree, once you confirm its session is finished.
   - **(b)** Close or remove that worktree first, then build here.
   - **(c)** Build on a new branch, `huy/ui-glass`, cut from `huy/ui-navigation`, and merge it in afterwards.
2. **Screenshot permission.** Step 8 uses macOS `screencapture`. The first time, macOS may ask you to allow Screen Recording for the terminal or app running the build. If it asks:
   1. Open **System Settings > Privacy & Security > Screen & System Audio Recording**.
   2. Turn on the app that is listed (Terminal, or Claude).
   3. Re-run step 8. It worked if the PNGs in `shots/` show the app window rather than an empty desktop.

## Follow-ups

- Continuous corners on buttons and fields, which would need custom painting instead of QSS. This is out of scope here, as accepted in E3.
- A live, moving backdrop. Qt Widgets can't do this cheaply.

## Approval Checklist

- [x] Open questions resolved (1: build in the existing worktree; 2: not needed, screenshots use QWidget::grab)
- [x] File list and steps confirmed ("Use that worktree", 2026-11-29)
- [ ] Brief items mapped: A1–A14, B1–B10, C1–C5, D1–D6 and E1–E3 each appear in Design or Steps
