ALTER TABLE attempts ADD COLUMN difficulty TEXT NOT NULL DEFAULT 'easy'
  CHECK (difficulty IN ('easy','medium','hard'));
--> statement-breakpoint
ALTER TABLE best_times ADD COLUMN difficulty TEXT NOT NULL DEFAULT 'easy'
  CHECK (difficulty IN ('easy','medium','hard'));
