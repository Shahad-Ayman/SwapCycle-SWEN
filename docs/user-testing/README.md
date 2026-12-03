# Outside user testing (Sprint 3, 5 December)

Goal: watch a few people who are **not on the team** use SwapCycle, especially the new **Suggested swaps** and
**Swap details** pages, and record what confused them. The kit:

| File | Use |
| --- | --- |
| [session-script.md](session-script.md) | What the facilitator says and the tasks the participant does |
| [questionnaire.md](questionnaire.md) | Short questionnaire after the tasks (5 minutes) |
| [results.md](results.md) | Where the team writes up every session and the fixes that follow |

## Who and how many

- **4 to 6 people** outside the team, ideally students who buy or swap books. Five sessions usually show most of the
  big problems.
- Each session takes about **20 minutes**: 2 min intro, 12 min tasks, 5 min questionnaire, 1 min thanks.
- One facilitator (talks) and one note-taker (writes, does not help). Rotate so everyone on the team runs one.

## Set-up (before each session)

1. Run the app locally from an empty database with the dev seed (see `docs/running-the-app.md`):
   ```bash
   docker compose down -v && docker compose up -d --build
   docker compose exec -T db sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB"' < database/seeds/dev_seed.sql
   cd frontend && npm run dev
   ```
   The seed has a three-way swap (Sara, Ali, Noor) and a direct swap (Sara and Ali).
2. Wait 10 seconds after the backend starts so the matching job has run once.
3. Open http://localhost:5173 in a fresh private window, logged out.
4. Give the participant the **seed** account `sara@example.com` (seed password, see `dev_seed.sql`). Never ask them to
   use their own e-mail or a real password.

## Privacy and consent

- Before starting, read the consent lines at the top of the session script and get a verbal yes. Anyone can stop at
  any time.
- Record **no names, e-mails, student numbers or photos**. Participants are P1, P2, ... in the notes. Only note a
  general description ("2nd-year engineering student").
- No audio or screen recording unless the participant agrees out loud; if they do, delete it once notes are written.
- Do not put raw notes in a public place; `results.md` holds only the anonymised summary.

## After the sessions

1. Fill in one block per participant in `results.md` the same day.
2. As a team, group the problems, rate each one (High: stopped the task; Medium: slowed them down; Low: cosmetic) and
   decide a fix or "won't fix" with a reason.
3. Open an issue for each fix and link it in the table.
