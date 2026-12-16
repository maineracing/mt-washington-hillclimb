-- Mirror scoreSQL() in leaderboard.mjs, including REAL division and rounding.
-- A change to a scoring multiplier needs a new migration for this expression.
CREATE INDEX best_times_rank ON best_times (
  CAST(ROUND((CASE difficulty
    WHEN 'easy' THEN 3600000000.0
    WHEN 'medium' THEN 4500000000.0
    WHEN 'hard' THEN 5400000000.0
  END) / elapsed_ms) AS INTEGER) DESC,
  elapsed_ms, finished_ms, initials, difficulty
);
--> statement-breakpoint
DROP INDEX IF EXISTS best_times_order;
