#pragma once

// How the student budgets. Kept apart from BudgetModel.h so the Controller header and the
// View can name it without seeing Model headers.
enum class BudgetPeriodKind { Monthly, Quarter };
