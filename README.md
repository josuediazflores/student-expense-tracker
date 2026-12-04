# SCU Student Budget

A desktop app for students to set category budgets, log purchases, and see what they can spend today and this week. Built for CSCI 187 with C++, Qt Widgets, and SQLite using the [course project template](https://github.com/jadekandel/CSCI-187-Template).

<img src="docs/screenshots/home.png" alt="Home screen with daily and weekly spending allowances and a weekly spending chart, using fictional budget data" width="420">

[Watch the silent demo (4:30)](https://drive.google.com/file/d/1WlGkhS7lxB1RaxJ5rOjelh6bBvnI53vG/view) · [Try the saved budget example](docs/example/README.md)

## What you can do

- **Home** shows what’s left to spend today and this week, upcoming bills, and your SCU dining points balance.
- **Budgets** shows spending and budget progress together. Choose **All expenses** to split spending by category, or **All budgets** to see each budget’s share of the selected period’s total limits. **Quarter** and **Year** combine budgets in the same category into one option. Choose a budget or category to see when you spent it.
- **Transactions** lets you search by name, view notes, import a CSV, and manage **Category Rules**. Use **Filters** to narrow the list by date range, category, tag, or amount.

## Build and run

Install CMake 3.16 or later, a C++17 compiler, and Qt 6 with the Widgets and SQL modules. On macOS with Homebrew, install the dependencies with `brew install cmake qt`.

From the repository root:

```sh
cmake -S . -B build
cmake --build build
```

On macOS, open `build/SCU Student Budget.app` or run `./build/app`. On Linux, run `./build/app`. On Windows, run `app.exe` from the generated build directory.

## Try your first budget

1. In **Budgets**, select **Add budget** and choose a category, amount, and date range.
2. Use **+** to log a purchase in that category.
3. Return to **Home** to see the updated allowance. Open the budget under **Monthly budgets** to see the matching purchase.

The [saved budget example](docs/example/README.md) includes a fictional budget and instructions for opening it in a separate demo profile.

## Run the tests

```sh
ctest --test-dir build --output-on-failure
```

GitHub Actions also builds and tests the app on pushes and pull requests.

## Project materials

- [Requirements](REQUIREMENTS.md) and [technical specifications](SPECIFICATIONS.md)
- [Architecture diagram](docs/diagrams/crc-diagram.pdf) and [database diagram](docs/diagrams/er-diagram.png)
- [Course materials, interviews, and presentation](docs/README.md)
