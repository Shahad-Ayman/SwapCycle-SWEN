import { Link, useParams } from 'react-router-dom';

import { isApiError } from '../../api/client';
import { getMatch } from '../../api/matches';
import ConditionBadge from '../../components/books/ConditionBadge';
import Badge from '../../components/ui/Badge';
import Card from '../../components/ui/Card';
import { useAsync } from '../../hooks/useAsync';
import type { MatchLeg } from '../../types';
import { errorMessage } from '../../utils/errors';
import { genreLabel, languageName } from '../../utils/format';
import { Alert, BackLink, LoadingState, PageHeading, linkClass } from '../PageParts';
import { swapLabel } from './matchLabels';

function CheckIcon() {
  return (
    <svg aria-hidden="true" viewBox="0 0 24 24" className="mt-0.5 h-5 w-5 shrink-0 text-success" fill="none" stroke="currentColor" strokeWidth="2.5">
      <path d="M5 12.5l4.5 4.5L19 7.5" strokeLinecap="round" strokeLinejoin="round" />
    </svg>
  );
}

function LegCard({ leg, step, total }: { leg: MatchLeg; step: number; total: number }) {
  const { book } = leg;
  return (
    <li>
      <Card>
        <p className="text-xs font-semibold uppercase tracking-wide text-slate">
          Step {step} of {total}
        </p>
        <h2 className="mt-1 font-display text-xl font-semibold text-navy">
          {leg.giver.displayName} <span aria-hidden="true">→</span>
          <span className="sr-only">gives to</span> {leg.receiver.displayName}
        </h2>
        <div className="mt-3 flex flex-wrap items-start justify-between gap-3">
          <div className="min-w-0">
            <p className="break-words font-semibold text-navy">{book.title}</p>
            <p className="text-sm text-slate">
              by {book.author}
              {book.edition ? ` · ${book.edition}` : ''} · {languageName(book.language)} · {genreLabel(book.genre)}
            </p>
            {book.exchangeArea && <p className="text-sm text-slate">Exchange area: {book.exchangeArea.name}</p>}
          </div>
          <ConditionBadge condition={book.condition} />
        </div>
        <h3 className="mt-4 text-sm font-semibold text-navy">Why this book</h3>
        <ul className="mt-2 space-y-2">
          {leg.reasons.map((reason) => (
            <li key={reason.code} className="flex gap-2 text-sm text-navy">
              <CheckIcon />
              <span>{reason.text}</span>
            </li>
          ))}
        </ul>
      </Card>
    </li>
  );
}

export default function MatchDetails() {
  const { matchId = '' } = useParams();
  const { data: match, error, loading } = useAsync(() => getMatch(matchId), [matchId]);
  const gone = isApiError(error) && error.status === 404;

  return (
    <div>
      <div className="mb-2">
        <BackLink to="/matches" label="Back to suggested swaps" />
      </div>
      <PageHeading title="Your swap" subtitle={match?.summary} />
      <div className="space-y-4">
        {loading && <LoadingState label="Loading this swap…" />}
        {!loading && gone && (
          <Alert tone="error">
            This swap is no longer available. A book may have been withdrawn or reserved, or a wish list entry
            changed.{' '}
            <Link to="/matches" className={linkClass}>
              See your other swaps
            </Link>
          </Alert>
        )}
        {!loading && error !== undefined && !gone && <Alert tone="error">{errorMessage(error)}</Alert>}
        {match && (
          <>
            <div>
              <Badge tone={match.size === 2 ? 'success' : 'neutral'}>{swapLabel(match.size)}</Badge>
            </div>
            <ol className="space-y-4" aria-label="Hand-overs in this swap">
              {match.legs.map((leg, index) => (
                <LegCard key={leg.book.copyId} leg={leg} step={index + 1} total={match.legs.length} />
              ))}
            </ol>
            <Alert tone="info">
              This is a suggestion. Nothing is reserved yet: the books stay available until everyone in the swap
              accepts a proposal. Sending proposals arrives with the exchange feature.
            </Alert>
          </>
        )}
      </div>
    </div>
  );
}
