CREATE TABLE best_times (
  initials TEXT PRIMARY KEY NOT NULL CHECK (length(initials) BETWEEN 2 AND 3 AND initials NOT GLOB '*[^A-Z]*'),
  elapsed_ms INTEGER NOT NULL CHECK (elapsed_ms > 0),
  finished_ms INTEGER NOT NULL
);
--> statement-breakpoint
CREATE INDEX best_times_order ON best_times(elapsed_ms, finished_ms, initials);
--> statement-breakpoint
CREATE TABLE attempts (
  ticket TEXT PRIMARY KEY NOT NULL,
  started_ms INTEGER NOT NULL
);
--> statement-breakpoint
CREATE INDEX attempts_expiry ON attempts(started_ms);
