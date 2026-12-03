# Feature priorities from the 2026 budgeting-app research

## Original Request

> The md file here is based on a research I did, determine what feature to build from most important to least important. The project is build on QT so certain features are limited

The research doc is "Building a Budgeting App in 2026: Features, Charts, Color, UX and Tech Stack" (kept outside the repo, in the `csci187/` folder).

## Goal

Rank the research's features for SCU Student Budget, so the team builds what matters most for SCU students and skips what a Qt desktop app can't do.

The research assumes React Native, a Postgres server and Plaid. This app is Qt 6 Widgets (Core, Widgets and Sql only), keeps its data in one SQLite file on the device, and shows a portrait, phone-style window. Most of the research's MVP list still applies. Features that need a server, a bank API, a push service or an LLM key do not.

## What the app can't do well

| Research feature | Why it doesn't fit |
| --- | --- |
| Bank linking (Plaid or Teller), daily sync | Needs a backend to hold API secrets, plus FTC Safeguards Rule duties. [dashboard-roadmap.md](dashboard-roadmap.md) already leaves it out. CSV import (rank 2) replaces it. |
| Household sharing, multi-device sync | There is no server. The data is one local SQLite file. |
| LLM categorization or assistant, receipt OCR | Needs network access and an API key shipped in a desktop app. Rules plus merchant memory cover most of the value. |
| Notifications while the app is closed | There is no background service. Notifications work only while the app runs (`QSystemTrayIcon::showMessage`). |
| Sankey, calendar heatmap, net worth, debt planner, multi-currency | Little value for students, and every chart is hand-drawn with `QPainter`. |

## Step 0: finish the planned pages, with the research's corrections

The planned pages already cover three research MVP items: rule-based categorization, a safe-to-spend number per day, and upcoming bills. Build them first, in the order [dashboard-roadmap.md](dashboard-roadmap.md) sets.

Each plan below has a "Research update (2026-12-02)" section with these changes. Read it before building that page.

| Change | Why (research section) | Plans |
| --- | --- | --- |
| Show status as an icon plus a word in three states: ✓ On track, ▲ Watch (85% used or ahead of pace), ! Over. Never color alone. | About 1 in 12 men can't tell red from green (3.1, 3.2) | [budget-page.md](budget-page.md), [home-dashboard.md](home-dashboard.md), [spending-page.md](spending-page.md) |
| Use a bullet bar with a pace tick for each category, not a small progress ring | People judge position and length more accurately than angle (2.1, 2.2) | [budget-page.md](budget-page.md), [home-dashboard.md](home-dashboard.md) |
| Show the spending breakdown as sorted horizontal bars first. Keep the ring as an optional summary of 5 slices or fewer. | Bars beat rings for "where is my money going" (2.2, 6.2) | [spending-page.md](spending-page.md), [home-dashboard.md](home-dashboard.md) |
| Make a burn-up line (spent so far against the ideal pace) the first graph on Home | Answers "am I okay this month?" in about 2 seconds (4.1, 6.2) | [home-dashboard.md](home-dashboard.md), [feature-foundation.md](feature-foundation.md) |
| Use a colorblind-safe palette: Okabe-Ito category colors and fixed status colors, checked in light and dark | Category colors must stay apart for colorblind users (3.3, 3.6) | [feature-foundation.md](feature-foundation.md) |
| Ask "Use Shopping for all Walmart?" when the user changes a named transaction's category | This is how apps learn rules without a settings page (4.3, 5.4) | [transaction-names-and-rules.md](transaction-names-and-rules.md) |

## New features, most to least important

Each feature gets its own `/plan` when its turn comes.

| Rank | Feature | Why it ranks here | How hard in Qt |
| --- | --- | --- | --- |
| 1 | **Dining points tracker** ([dining-points.md](dining-points.md)): Benson and Cellar Market buckets, a quarter end date, "safe pace vs. your pace", and a warning about points that will go unused | It is in REQUIREMENTS.md, it came from SCU interviews, and the research calls it the standout student feature. No major app has it. | Easy: local data plus the existing chart widgets |
| 2 | **CSV import** of bank statements, skipping duplicates and running each row through the category rules | Stands in for bank linking and fills in history quickly. CSV export already exists. | Easy: plain file parsing |
| 3 | **Alerts** when a category nears or passes its limit (the user sets the threshold) and when a bill is due soon | It is in REQUIREMENTS.md and is research MVP item 8. It builds on the budget warnings the app already has. | Easy: an in-app banner, plus a notification while the app is open |
| 4 | **Quarter budget period**, with a lump sum (financial aid refund, allowance) spread over the quarter's weeks | REQUIREMENTS.md asks for monthly, quarterly or custom periods, and SCU runs on quarters | Medium: changes how the monthly budget is counted |
| 5 | **Restore deleted expenses for 7 days** | It is in REQUIREMENTS.md, and today a delete can't be undone | Easy: mark rows deleted instead of removing them |
| 6 | **Savings goals** with a target date, a progress bar and a projected finish date | Research MVP item 7. Cheap to build and motivating. Only useful for students with an income. | Easy |
| 7 | **Recurring charge and subscription detection** ("Spotify, $11.99 a month, $144 a year") | Research MVP item 6. It needs transaction names and imported history (rank 2) to find anything. | Medium: matching names and amounts over months |
| 8 | **Category rollover**: what's left (or overspent) carries into next month | Research MVP item 4, the YNAB method | Medium |
| 9 | **Split one expense across categories** (a Target run that is part groceries, part household) | Research MVP. The roadmap had left it out. | Medium: a new splits table |
| 10 | **Roommate IOUs**: split rent and groceries, track who owes whom, mark it settled | Research "next" tier and a common student need. Local only, no payment links. | Medium |
| 11 | **Starter budget from history** during first-run setup | Research onboarding. Needs CSV import (rank 2) first. | Easy once rank 2 exists |
| 12 | **Hide-amounts toggle and Touch ID lock** | Trust features, and handy when showing the app in class | The toggle is easy. Touch ID needs Objective-C++, like `src/MacAccessibility.mm`. |

## Open Questions

None. The ranking calls were delegated.

## Approval Checklist

- [ ] The ranking order is right.
- [ ] The out-of-scope list is right.
- [ ] The Step 0 corrections should go into the page plans before those pages are built.

## Clean Docs

2026-12-02, file mode (`docs/plans` is not yet committed). Graded this file and the "Research update (2026-12-02)" sections in the five page plans.

Verdict: **CLEAN**. No findings.
