-- Performance seed: a busy campus for scripts/perf/run-perf.sh.
-- 3,000 readers, 15,000 available copies of 2,000 titles, 24,000 wish list
-- entries (half exact titles, half genre interests), 3,000 more copies that are
-- reserved or withdrawn (search must skip them), plus books and wishes for the
-- account the script logs in with. The same shape as the in-memory
-- MatchingPerformanceTest, so the two sets of numbers can be compared.
--
-- LOCAL DATABASES ONLY. Seed readers get the password hash '!', which no
-- password verifies, so nobody can log in as them. Run on an empty database:
--   docker compose exec -T db sh -c 'psql -v ON_ERROR_STOP=1 -U "$POSTGRES_USER" -d "$POSTGRES_DB"' < scripts/perf/seed.sql
\set ON_ERROR_STOP on
SELECT setseed(0.36);

BEGIN;

CREATE TEMP TABLE perf_genres (n INT PRIMARY KEY, genre TEXT NOT NULL);
INSERT INTO perf_genres VALUES
    (0,'FICTION'),(1,'MYSTERY'),(2,'SCIENCE_FICTION'),(3,'FANTASY'),(4,'ROMANCE'),(5,'THRILLER'),
    (6,'BIOGRAPHY'),(7,'HISTORY'),(8,'TRAVEL'),(9,'SCIENCE'),(10,'TECHNOLOGY'),(11,'ART_DESIGN'),
    (12,'SELF_HELP'),(13,'BUSINESS'),(14,'POETRY'),(15,'OTHER');

INSERT INTO users (email, password_hash, display_name, meeting_area_id, onboarding_completed)
SELECT 'perf-reader-' || i || '@example.invalid', '!', 'Reader ' || i, 1 + (i % 6), TRUE
FROM generate_series(0, 2999) AS i;

INSERT INTO book_descriptions (title, author, language, genre)
SELECT 'Title ' || t, 'Author ' || (t % 400), 'en', g.genre
FROM generate_series(0, 1999) AS t JOIN perf_genres g ON g.n = t % 16;

-- Five available copies per seed reader, one more reserved or withdrawn.
INSERT INTO book_copies (description_id, owner_id, condition, exchange_area_id, status)
SELECT d.id, u.id,
       (ARRAY['NEW','LIKE_NEW','GOOD','FAIR','POOR'])[1 + floor(random() * 5)::int],
       1 + floor(random() * 6)::int,
       CASE WHEN b < 5 THEN 'AVAILABLE' WHEN b % 2 = 0 THEN 'RESERVED' ELSE 'WITHDRAWN' END
FROM users u
CROSS JOIN generate_series(0, 5) AS b
JOIN book_descriptions d ON d.title = 'Title ' || ((hashtext(u.email || b) & 2147483647) % 2000)
WHERE u.email LIKE 'perf-reader-%';

-- Eight wishes per seed reader. Duplicates are skipped by the unique index.
INSERT INTO wish_items (user_id, kind, title, genre, min_condition, priority)
SELECT u.id,
       CASE WHEN w % 2 = 0 THEN 'TITLE' ELSE 'INTEREST' END,
       CASE WHEN w % 2 = 0 THEN 'Title ' || ((hashtext(u.email || 'w' || w) & 2147483647) % 2000) END,
       CASE WHEN w % 2 = 1 THEN (SELECT genre FROM perf_genres WHERE n = (hashtext(u.email || 'g' || w) & 2147483647) % 16) END,
       CASE WHEN w % 2 = 1 THEN (ARRAY['GOOD','FAIR','POOR'])[1 + floor(random() * 3)::int] END,
       (ARRAY['HIGH','MEDIUM','LOW'])[1 + floor(random() * 3)::int]
FROM users u CROSS JOIN generate_series(0, 7) AS w
WHERE u.email LIKE 'perf-reader-%'
ON CONFLICT DO NOTHING;

-- The account the script registers gets the same kind of shelf and wish list.
INSERT INTO book_copies (description_id, owner_id, condition, exchange_area_id)
SELECT d.id, u.id, 'GOOD', 1
FROM users u CROSS JOIN generate_series(0, 4) AS b
JOIN book_descriptions d ON d.title = 'Title ' || (b * 397 % 2000)
WHERE u.email = 'perf@example.com';

INSERT INTO wish_items (user_id, kind, title, genre, priority)
SELECT u.id,
       CASE WHEN w % 2 = 0 THEN 'TITLE' ELSE 'INTEREST' END,
       CASE WHEN w % 2 = 0 THEN 'Title ' || (w * 251 % 2000) END,
       CASE WHEN w % 2 = 1 THEN (SELECT genre FROM perf_genres WHERE n = w * 5 % 16) END,
       'MEDIUM'
FROM users u CROSS JOIN generate_series(0, 7) AS w
WHERE u.email = 'perf@example.com'
ON CONFLICT DO NOTHING;

COMMIT;
ANALYZE;

SELECT (SELECT count(*) FROM users) AS users,
       (SELECT count(*) FROM book_copies WHERE status = 'AVAILABLE') AS available_copies,
       (SELECT count(*) FROM wish_items) AS wishes;
