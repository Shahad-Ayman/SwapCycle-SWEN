import { useState } from 'react';
import { Link } from 'react-router-dom';

import { listMatches, listRecommendations } from '../../api/matches';
import BookCard from '../../components/books/BookCard';
import Badge from '../../components/ui/Badge';
import Card from '../../components/ui/Card';
import { useAsync } from '../../hooks/useAsync';
import type { Match, MatchBook } from '../../types';
import { errorMessage } from '../../utils/errors';
import { Alert, EmptyState, LoadingState, PageHeading, Pagination, linkClass } from '../PageParts';
import { swapLabel } from './matchLabels';

const PAGE_SIZE = 10;
const RECOMMENDATION_COUNT = 6;

function BookLine({ label, book, person }: { label: string; book: MatchBook; person: string }) {
  return (
    <div className="min-w-0">
      <p className="text-xs font-semibold uppercase tracking-wide text-slate">{label}</p>
      <p className="truncate font-display text-lg font-semibold text-navy">{book.title}</p>
      <p className="truncate text-sm text-slate">
        by {book.author} · {person}
      </p>
    </div>
  );
}

function MatchCard({ match }: { match: Match }) {
  const first = match.legs[0];
  const last = match.legs[match.legs.length - 1];
  return (
    <li>
      <Card className="flex h-full flex-col gap-4">
        <div className="flex flex-wrap items-center gap-2">
          <Badge tone={match.size === 2 ? 'success' : 'neutral'}>{swapLabel(match.size)}</Badge>
        </div>
        <p className="text-navy">{match.summary}</p>
        <div className="grid gap-4 sm:grid-cols-2">
          <BookLine label="You give" book={match.youGive} person={`to ${first.receiver.displayName}`} />
          <BookLine label="You get" book={match.youReceive} person={`from ${last.giver.displayName}`} />
        </div>
        <div className="mt-auto border-t border-soft pt-3">
          <Link
            to={`/matches/${match.id}`}
            className={linkClass}
            aria-label={`See why this ${swapLabel(match.size).toLowerCase()} works: you give ${match.youGive.title} and get ${match.youReceive.title}`}
          >
            See why this works
          </Link>
        </div>
      </Card>
    </li>
  );
}

function Recommendations() {
  const { data, error, loading } = useAsync(() => listRecommendations({ pageSize: RECOMMENDATION_COUNT }), []);
  return (
    <section aria-labelledby="recommended-title" className="space-y-3 pt-8">
      <h2 id="recommended-title" className="font-display text-2xl font-semibold text-navy">
        Recommended for you
      </h2>
      <p className="text-sm text-slate">Picked from your interests, your wish list and books you have swapped for.</p>
      {loading && <LoadingState label="Finding books you might like…" />}
      {!loading && error !== undefined && <Alert tone="error">{errorMessage(error)}</Alert>}
      {!loading && data && data.items.length === 0 && (
        <p className="text-slate">
          Nothing yet. Add some{' '}
          <Link to="/profile/edit" className={linkClass}>
            reading interests
          </Link>{' '}
          to get recommendations.
        </p>
      )}
      {data && data.items.length > 0 && (
        <ul className="grid gap-4 md:grid-cols-2">
          {data.items.map((item) => (
            <li key={item.listing.id}>
              <BookCard
                listing={item.listing}
                to={`/books/${item.listing.id}`}
                footer={<p className="text-xs text-navy">{item.reasons[0]}</p>}
              />
            </li>
          ))}
        </ul>
      )}
    </section>
  );
}

export default function SuggestedMatches() {
  const [page, setPage] = useState(1);
  const { data, error, loading } = useAsync(() => listMatches({ page, pageSize: PAGE_SIZE }), [page]);

  return (
    <div>
      <PageHeading
        title="Suggested swaps"
        subtitle="Swaps where everyone gives one book and gets one they asked for. Direct swaps come first."
      />
      <div className="space-y-4">
        {loading && <LoadingState label="Looking for swaps…" />}
        {!loading && error !== undefined && <Alert tone="error">{errorMessage(error)}</Alert>}
        {!loading && data && data.total === 0 && (
          <EmptyState title="No swaps yet">
            Swaps appear when someone has a book on your{' '}
            <Link to="/wishlist" className={linkClass}>
              wish list
            </Link>{' '}
            and wants one of{' '}
            <Link to="/my-books" className={linkClass}>
              your books
            </Link>
            . We check for new ones every few minutes.
          </EmptyState>
        )}
        {data && data.items.length > 0 && (
          <>
            <p className="text-sm text-slate" aria-live="polite">
              {data.total === 1 ? '1 swap found' : `${data.total} swaps found`}
            </p>
            <ul className="grid gap-4 md:grid-cols-2">
              {data.items.map((match) => (
                <MatchCard key={match.id} match={match} />
              ))}
            </ul>
            <Pagination page={data.page} pageSize={data.pageSize} total={data.total} onChange={setPage} />
          </>
        )}
      </div>
      <Recommendations />
    </div>
  );
}
