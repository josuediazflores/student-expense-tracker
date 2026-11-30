# Design panel report: rounded glass UI (2026-11-29)

- **Target:** SCU Student Budget on `huy/ui-navigation` at commit `42d9f27`. The files reviewed were `src/GlassSheet.*`, `src/BudgetView.cpp` and `src/GlassMath.cpp`.
- **Brief:** [brief.md](../../design-briefs/rounded-glass-ui/brief.md).
- **Evidence the critics were given:** [shots/](shots/), [contrast.txt](contrast.txt) and [behaviour-checks.txt](behaviour-checks.txt).
- **Full reviews, word for word:** [raw/](raw/).
- **Checklist to tick:** [decisions.md](decisions.md).

## Scoreboard

| Critic | Score | Its headline |
|---|---|---|
| Vercel guidelines | 8/10 | Motion, exits and focus are right. The income form's errors and long content are weak. |
| Emil Kowalski | 8/10 | The motion is good. Reduce Motion drops the fade, and per-frame work is heavier than needed. |
| ibelick ui-skills | 8/10 | The baseline is right. One real regression: the mobile "+ Add a bill" button. |
| Taste | 7/10 | Deliberate and plain. One square button, and a saturated blue smear in dark mode. |
| Impeccable | 7/10 | The step-back works. The mobile capsule breaks, and the focus ring on the primary button is heavy. |
| UI/UX Pro Max | 7/10 | Hygiene is right. The touch-height miss is in the 390px view. |
| Anthropic frontend-design | 7/10 | A committed moment. The square button and the mobile edge seam weaken it. |
| Brand reference (Apple) | 7/10 | The sheet tokens are exact. The capsule grammar breaks in three places. |
| **Average** | **7.4/10** | |

## Consensus (2 or more critics)

1. **"+ Add a bill" is square and 32px tall in mobile view.** All 8 critics raised it. I confirmed it in the code: the button is built after mobile view is already on, so it keeps the desktop height. This is a bug I introduced.
2. **The black focus ring on the primary button.** 5 critics. Four say change it and one says keep it and document it.
3. **A dark band down the right edge of the mobile backdrop.** 3 critics. I confirmed it is a blur edge artifact. It is not the scrollbar Impeccable blamed, because it appears over pages with no scrollbar too.
4. **The mobile bottom-nav selection is a rounded rectangle, not a capsule.** 3 critics. The radius is 16 on a 56px-tall item.
5. **The income-setup error is far from its field and not linked to it.** 3 critics.
6. **Dates break across lines** ("Dec / 19, 2026"). 2 critics.
7. **Each animation frame repaints the whole backdrop.** 2 critics.
8. **The 4px progress bars have square ends,** because the 3px radius is more than half their height. 2 critics.

## Single-critic findings worth a look

- Reduce Motion should keep the fade and drop only the movement (Emil).
- The sheet has no scroll area for long bill lists (Vercel).
- Focus can land on the wrong bill (Vercel).
- The sheet has no dialog role or heading for VoiceOver (Vercel).
- Text people read uses muted grey instead of ink (Taste).
- Dark mode's saturated backdrop smear competes with the sheet (Taste).
- Light-mode glass is under-expressed (Anthropic).
- The bill amounts need a "Per month" caption (UI/UX Pro Max).
- Income setup never sets an escape button (ibelick).
- Glyph icons, × and +, don't match the drawn nav icons (Impeccable).
- Category names use the accent colour (Impeccable).
- The dark nav colour is #2a2a2c, where the brief said #272729 (brand-ref).
- Two different blues appear on one screen (brand-ref).

## Disagreements

- **How strong the glass should be.** Anthropic wants a lighter tint and more saturation in light mode. Taste wants less saturation in dark mode. The two can both be done.
- **Reduce Motion.** Emil wants a fade only. Vercel lists "no fade" as already working, and the brief allowed either.
- **The primary focus ring.** Four critics say change it. UI/UX Pro Max says keep it, because an accent ring on an accent fill would be invisible.

## Conflicts with project rules (the brief wins unless you change it)

These critic sources go against decisions already in the brief:

| Critic source | Against |
|---|---|
| Vercel: warn about unsaved changes | A8, scrim and Escape always cancel |
| Anthropic: avoid default typefaces | E2, system font |
| Impeccable and Anthropic: avoid the hero-metric layout | B3 |
| Brand-ref: Apple uses no shadows | D3 |
| Taste: no glass | E1 |
| ibelick: no custom easing | D2 |
| Emil: slide the bottom sheet in fully | A7, 8px rise |
| UI/UX Pro Max: exit at 60–70% of entry, and use springs | D2 |
| Vercel: Title Case | The house style is sentence case |

## What already works (don't touch)

- **One blurred snapshot, flat fills, no glows.** The step-back effect is earned, not decoration.
- **Motion.** One ease-out bezier, 200ms in and 150ms out, an 8px rise, a close that reverses from wherever the sheet is, and no animation on page switches.
- **Keyboard and dialog behaviour.** Delete defaults to Cancel. Focus is trapped and then restored. Escape and a scrim click cancel. All 27 checks pass in all 4 modes.
- **Contrast.** The lowest text contrast on a composited sheet is 4.95:1.
- **Apple tokens on the sheet:** #fafafc and #2a2a2c fills and a 0.08 hairline. The bottom sheet rounds only its top corners.
- **Plain copy that names the action,** sentence case, and no eyebrows or monospace labels.
