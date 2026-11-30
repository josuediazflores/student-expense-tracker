### Brand reference (Apple primary, Claude neighbour): score 7/10 on this lens
The sheet itself matches Apple closely: the pearl and tile-2 fills, the 0.08 hairline, continuous corners and a frosted scrim. Fidelity breaks at the capsule grammar, because three controls lose or miss their capsule radius once Qt drops a radius larger than half the control's height.

**Findings**
| # | Severity | Where | Problem | Rule (cited) | Fix |
|---|---|---|---|---|---|
| 1 | high | `light-mobile-income-setup.png`, "+ Add a bill" (square grey rectangle) | `makeButton` uses `asControl`, which sets a fixed height of 32 (`BudgetView.cpp:178,1576`). `applyControlHeight()` only resizes controls that already exist, so a control built after switching to mobile view stays 32px tall. The QSS radius is `%14` = 44/2 = 22, which is more than half of 32, so Qt draws square corners. This is the only square button in the sheet. | apple/DESIGN.md:418, 507 (pill grammar, no mixed radii); brief A4 | Use `setFixedHeight(controlHeight())` for controls created inside sheets, or call `applyControlHeight()` after building the sheet. |
| 2 | med | Category bars in `light-desktop-page-dashboard.png` (square ends) | `makeSpendingProgress(..., 4)` at `:718` combined with `border-radius: 3px` (`:1127-1128`). 3 is more than half of 4, so the ends render square. Only the 6px bar at `:578` is a true capsule. | brief A3/A4; apple:507 | Set the radius to height/2 for each bar (a property per height), or make both bars 6px. |
| 3 | med | Bottom nav selected item (`dark-mobile-page-dashboard.png`) | The selection is a 16px rounded rectangle on a 56px item (62 minus 3+3 margin), not a capsule. 16 is not on the 10/14/20/half-height scale. It also sits 3px from the window edge. | apple:418, 507; brief A3, A5 | Give the selection a fixed height (for example 32) with radius 16 behind the icon only, or radius 28 on the full item. |
| 4 | low | `QPushButton[primary]:focus` (`:1166`), "Update existing budget" | A 2px black `palette(text)` ring on the blue pill reads heavy, and it shows whenever the sheet opens because the default button takes focus. | apple:300, 440 (focus = 2px #0071e3-family outline) | Use a lighter accent ring (`accent.lighter(130)`) or an offset ring. |
| 5 | low | Link colour `%9` #1758b5 / #92baff vs accent | Two different blues appear on one screen: the accent fills and the hardcoded link blue. | apple:491, 501 (one interactive blue); brief A11 | Derive the link colour from the accent and keep the 4.5:1 check. |
| 6 | low | `QPushButton[primary] font-weight:600` (`:1162`) | Apple's pill label is weight 400. | apple:438 | Keep 600 only if B3/B7 wants it; otherwise drop to 400. |

**What already works**
- `GlassSheet.cpp:216-218`: the sheet fill is #fafafc (surface-pearl) in light and #2a2a2c (tile-2) in dark, with an `rgba(0,0,0,0.08)` hairline. These are exact Apple tokens (apple:20-22, 396).
- Continuous-corner path, top-only corners on the bottom sheet, the blur done once with 1.4x saturation, and no gradients. This matches apple:405 and 326 and brief A14.
- Page neutrals #f5f5f7 / #ffffff / #1d1d1f, square full-bleed sidebar and bottom bar, and the 40/20 sidebar capsule (apple:305, 314, 505).

**Conflicts with project rules**
- Brief D3 puts a light-mode shadow on the sheet. Apple allows exactly one shadow, on product imagery only (apple:400, 502). This was the owner's decision, so keep the shadow.
- The project uses macOS 13pt body text (B3). Apple's body is 17px (apple:359). The project is native macOS, so keep 13pt.

**Brief compliance**
| Brief ID | Status | Evidence |
|---|---|---|
| A2/D4 | Met | 88% alpha at `GlassSheet.cpp:215`, worst text contrast 4.95:1 (contrast.txt) |
| A3 | Partly | 10/14/20/half-height are used, but the bottom nav's 16 and the progress bars' 3 fall outside the scale |
| A4 | Partly | "Add a bill" fails at 32px tall with radius 22; the 4px bars fail too |
| A5 | Partly | Selection is a filled item with no top border, but it is not a capsule on mobile |
| A11 | Met | No cream, terracotta or serif; the accent comes from `QPalette::Accent` |
| A12 | Met | The only shadow is painted under the sheet, in light mode |
| A14 | Met | No `qlineargradient` |
| B5 | Partly | Dark nav uses #2a2a2c (`%12`, `:1119`) where #272729 was specified |
| B6 | Met | Full-bleed regions stay square |
| B7 | Met | Weights are DemiBold/600 only |

Files: `/private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/BudgetView.cpp`, `/private/tmp/claude-501/-Users-tranquanghuy--claude-spares-spare-boVdiH/94192af1-36b1-4e85-bfd7-399c25c5e82f/scratchpad/wt-nav/src/GlassSheet.cpp`
