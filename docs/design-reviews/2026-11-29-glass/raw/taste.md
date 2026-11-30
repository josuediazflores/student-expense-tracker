### Taste Skill (Leonxlnx/taste-skill) — score 7/10 on this lens
The sheets look deliberate and Apple-plain, with one clear focal point and no generated-page tells. Two places still break the "one system" rule: a square, 32px "+ Add a bill" button in the 390 view, and a blurred blue smear in dark mode that competes with the sheet.

**Findings**
| # | Severity | Where | Problem | Rule (cited) | Fix |
|---|---|---|---|---|---|
| 1 | high | `light-mobile-income-setup.png`, "+ Add a bill"; `BudgetView.cpp:1576` | This is the only square button on the page, and it is 32px tall. The cause: `makeButton` → `asControl` (`:178`) fixes the height at `kDesktopControlHeight` when the sheet is built, after `applyControlHeight()` has already run. The QSS radius is then the mobile capsule value (22), which is more than half of 32, so Qt drops the rounding. | system.md "Radius and buttons" (one button shape, 44px); SKILL.md §5 "One system: one button pair… one radius scale" | Build it with `setFixedHeight(controlHeight())`, as the fields on `:1507` already do |
| 2 | med | `dark-desktop-delete-confirm.png` and `dark-mobile-delete-confirm.png`, the blurred band above the sheet | After the sheet, the saturated blue smear of the primary button is the strongest mass on screen, so the squint test shows two focal points | critique.md pass 1 and 2 (one answer, two or three masses); system.md Colour ("accent under 3% of a screen elsewhere") | Lower `kSaturation` in dark mode, or tint the backdrop more heavily where it is saturated |
| 3 | med | `light-desktop-income-setup.png`, both intro paragraphs and the bills hint (`:1497`, `:1520`, `muted=true`) | Text people actually read is set in muted grey. The worst measured contrast is 4.95:1 | system.md Type: "Text people read… in `--ink` at 7:1… `--muted` only for labels, dates, meta" | Make these labels ink; keep muted for placeholders only |
| 4 | low | `light-desktop-budget-conflict.png` ("Dec / 19, 2026"); `dark-mobile-delete-confirm.png` ("29, / 2026?") | Dates break across lines, and on mobile the year is left alone on the last line | system.md Type: "a number never breaks from its unit" | Join the date parts with U+00A0 when formatting |
| 5 | low | `light-desktop-budget-conflict.png`, the primary button | The focus ring is 2px black (`palette(text)`, `:1166`), while every other control uses an accent ring. It reads as a heavy outline | system.md Access ("the kit's ring… 2px in `--action`") | Add a 2px gap ring in accent outside the fill, or draw the ring in the window ground colour |
| 6 | low | Mobile sheet shots, right edge of the backdrop | A dark vertical band shows in the backdrop. It is absent on the unblurred page (`light-mobile-page-transactions.png`). It is probably the `Qt::black` ground or a scrollbar caught in the grab (`GlassSheet.cpp:95`) | critique.md pass 5 (holes, frame) | Fill with the window colour, or grab without the scrollbar |

**What already works**
- On every sheet the title, the sentence and the actions form one composed block. Copy is plain and specific ("Delete the Dining out expense of $12.50 on Nov 29, 2026?"), with no slop words or stock lines.
- There is one translucent surface, flat fills, no gradient and no shadow on anything at rest. The bottom sheet at 390 has full-width stacked buttons.
- The dashboard has one hero figure and sentence case throughout, with no eyebrows or monospace labels.

**Conflicts with project rules**
- tells.md §1 warns on glass panels, and system.md Nav bans blur and transparency. Brief E1/A2 override both on this branch. Only one glass surface exists, so the warn threshold (2 or more) is not reached.
- critique.md §3 caps any shadow at 6.5. Brief D3 approves the light-mode sheet shadow.
- system.md allows at most two buttons in a row. The budget conflict sheet needs three because A6 says behaviour must not change.

**Brief compliance**
| Brief ID | Status | Evidence |
|---|---|---|
| A1 | Met | Every sheet shot has the backdrop blurred, with no readable text behind it |
| A3/A4 | Partly | "+ Add a bill" is square on mobile (finding 1). The bottom-nav selected item is a 16px rounded rectangle, not a half-height capsule (`:1192`; `light-mobile-page-transactions.png`) |
| A5 | Partly | The desktop selected item is a capsule. The mobile one is not (see A4) |
| A11 | Met | System blue and the system font, no cream, terracotta or serif |
| A12 | Met | The only shadow is the one painted under the sheet (`GlassSheet.cpp:112`) |
| B3 | Met | Text is 13pt or larger and the dashboard has one hero figure |
| B4 | Met | Two `1px solid %3` borders remain, on fields and buttons (`:1135`, `:1156`) |
| B10 | Met | The 390 sheets round only their top corners |
| C3 | Met | The nav is a plain full-width bar |
