-- 010_match_suggestions
-- Swaps found by the matching job, so each one is recorded once and readers
-- are told about a new suitable swap only once.
--
-- dedupe_key   SHA-256 (hex) of the cycle rotated so the lowest user id gives
--              first, then its ordered "user:copy" pairs (see CycleFinder.h).
--              The same readers swapping the same copies always get the same
--              key, so a swap is never recorded twice.
-- closed_at    Set when a later run no longer finds the swap (a book was
--              withdrawn or reserved, or a wish was ticked off). Cleared if it
--              is found again. Rows are never deleted.
--
-- These rows are suggestions only. Proposals, acceptance and reservations
-- belong to the exchange module.

CREATE TABLE match_suggestions (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    dedupe_key      TEXT NOT NULL UNIQUE CHECK (dedupe_key ~ '^[0-9a-f]{64}$'),
    cycle_size      SMALLINT NOT NULL CHECK (cycle_size IN (2, 3)),
    first_found_at  TIMESTAMPTZ NOT NULL DEFAULT now(),
    last_found_at   TIMESTAMPTZ NOT NULL DEFAULT now(),
    closed_at       TIMESTAMPTZ
);

CREATE INDEX idx_match_suggestions_open ON match_suggestions (last_found_at) WHERE closed_at IS NULL;

CREATE TABLE match_suggestion_participants (
    suggestion_id  UUID NOT NULL REFERENCES match_suggestions (id) ON DELETE CASCADE,
    user_id        UUID NOT NULL REFERENCES users (id) ON DELETE CASCADE,
    gives_copy_id  UUID NOT NULL REFERENCES book_copies (id),
    -- When this reader was told about the swap; NULL until then.
    notified_at    TIMESTAMPTZ,
    PRIMARY KEY (suggestion_id, user_id)
);

CREATE INDEX idx_match_participants_user ON match_suggestion_participants (user_id);
CREATE INDEX idx_match_participants_unnotified ON match_suggestion_participants (suggestion_id)
    WHERE notified_at IS NULL;
