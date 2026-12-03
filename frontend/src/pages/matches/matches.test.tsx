import { render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { MemoryRouter, Route, Routes } from 'react-router-dom';
import { beforeEach, describe, expect, it, vi } from 'vitest';

import { ApiError } from '../../api/client';
import * as matchesApi from '../../api/matches';
import type { BookListing, Match, MatchBook } from '../../types';
import MatchDetails from './MatchDetails';
import SuggestedMatches from './SuggestedMatches';

vi.mock('../../api/matches', () => ({
  listMatches: vi.fn(),
  getMatch: vi.fn(),
  listRecommendations: vi.fn(),
}));

const api = vi.mocked(matchesApi);
const MATCH_ID = 'b'.repeat(64);

function book(copyId: string, title: string, overrides: Partial<MatchBook> = {}): MatchBook {
  return {
    copyId,
    title,
    author: 'An Author',
    edition: '',
    language: 'en',
    genre: 'MYSTERY',
    condition: 'GOOD',
    exchangeArea: { id: 1, name: 'Main Library' },
    ...overrides,
  };
}

const you = { id: 'u-sara', displayName: 'You' };
const ali = { id: 'u-ali', displayName: 'Ali' };
const noor = { id: 'u-noor', displayName: 'Noor' };

function threeWay(): Match {
  const hound = book('c1', 'The Hound of the Baskervilles');
  const patagonia = book('c2', 'In Patagonia', { genre: 'TRAVEL' });
  const walk = book('c3', 'Long Walk to Freedom', { genre: 'BIOGRAPHY' });
  return {
    id: MATCH_ID,
    size: 3,
    summary: 'A three-way swap: no direct swap works between you, Ali and Noor, but if each of you gives one book, everyone receives a book they asked for.',
    youGive: hound,
    youReceive: walk,
    legs: [
      { giver: you, receiver: ali, book: hound, reasons: [{ code: 'WISHLIST_INTEREST', text: 'Ali is looking for mystery books.' }] },
      { giver: ali, receiver: noor, book: patagonia, reasons: [{ code: 'WISHLIST_INTEREST', text: 'Noor is looking for travel books.' }] },
      {
        giver: noor,
        receiver: you,
        book: walk,
        reasons: [
          { code: 'WISHLIST_TITLE', text: '“Long Walk to Freedom” is on your wish list.' },
          { code: 'CONDITION', text: 'Its condition (Good) meets your minimum of Fair.' },
        ],
      },
    ],
  };
}

function listing(id: string, title: string): BookListing {
  return {
    id,
    title,
    author: 'Carl Sagan',
    edition: '',
    language: 'en',
    genre: 'SCIENCE',
    condition: 'LIKE_NEW',
    conditionNotes: '',
    status: 'AVAILABLE',
    exchangeArea: null,
    owner: { id: 'u-x', displayName: 'Omar' },
    photos: [],
    createdAt: '2026-11-20T10:00:00Z',
  };
}

function renderAt(path: string) {
  return render(
    <MemoryRouter initialEntries={[path]}>
      <Routes>
        <Route path="/matches" element={<SuggestedMatches />} />
        <Route path="/matches/:matchId" element={<MatchDetails />} />
      </Routes>
    </MemoryRouter>,
  );
}

beforeEach(() => {
  vi.resetAllMocks();
  api.listRecommendations.mockResolvedValue({ items: [], page: 1, pageSize: 6, total: 0 });
});

describe('SuggestedMatches', () => {
  it('shows each swap with what you give and get', async () => {
    api.listMatches.mockResolvedValue({ items: [threeWay()], page: 1, pageSize: 10, total: 1 });
    renderAt('/matches');

    expect(await screen.findByText('1 swap found')).toBeInTheDocument();
    expect(screen.getByText('3-way swap')).toBeInTheDocument();
    expect(screen.getByText('The Hound of the Baskervilles')).toBeInTheDocument();
    expect(screen.getByText(/to Ali/)).toBeInTheDocument();
    expect(screen.getByText('Long Walk to Freedom')).toBeInTheDocument();
    expect(screen.getByText(/from Noor/)).toBeInTheDocument();
    expect(screen.getByRole('link', { name: /See why this 3-way swap works/ })).toHaveAttribute(
      'href',
      `/matches/${MATCH_ID}`,
    );
  });

  it('explains what to do when there are no swaps', async () => {
    api.listMatches.mockResolvedValue({ items: [], page: 1, pageSize: 10, total: 0 });
    renderAt('/matches');
    expect(await screen.findByRole('heading', { name: 'No swaps yet' })).toBeInTheDocument();
    expect(screen.getByRole('link', { name: 'wish list' })).toHaveAttribute('href', '/wishlist');
  });

  it('shows a readable error', async () => {
    api.listMatches.mockRejectedValue(new ApiError(0, 'NETWORK_ERROR', 'Could not reach the server.'));
    renderAt('/matches');
    expect(await screen.findByRole('alert')).toHaveTextContent('Could not reach the server.');
  });

  it('pages through swaps', async () => {
    api.listMatches.mockResolvedValue({ items: [threeWay()], page: 1, pageSize: 10, total: 25 });
    renderAt('/matches');
    await userEvent.click(await screen.findByRole('button', { name: 'Next' }));
    expect(api.listMatches).toHaveBeenLastCalledWith({ page: 2, pageSize: 10 });
  });

  it('shows recommendations with their reason', async () => {
    api.listMatches.mockResolvedValue({ items: [], page: 1, pageSize: 10, total: 0 });
    api.listRecommendations.mockResolvedValue({
      items: [{ listing: listing('11111111-1111-4111-8111-111111111111', 'Cosmos'), reasons: ['Matches your interest in Science.'] }],
      page: 1,
      pageSize: 6,
      total: 1,
    });
    renderAt('/matches');
    const section = await screen.findByRole('region', { name: 'Recommended for you' });
    expect(await within(section).findByText('Cosmos')).toBeInTheDocument();
    expect(within(section).getByText('Matches your interest in Science.')).toBeInTheDocument();
  });
});

describe('MatchDetails', () => {
  it('lists every hand-over with its reasons', async () => {
    api.getMatch.mockResolvedValue(threeWay());
    renderAt(`/matches/${MATCH_ID}`);

    const steps = await screen.findByRole('list', { name: 'Hand-overs in this swap' });
    expect(within(steps).getAllByText(/^Step \d of 3$/)).toHaveLength(3);
    expect(within(steps).getByRole('heading', { name: /Noor\s*→?\s*gives to\s*You/ })).toBeInTheDocument();
    expect(screen.getByText('“Long Walk to Freedom” is on your wish list.')).toBeInTheDocument();
    expect(screen.getByText('Its condition (Good) meets your minimum of Fair.')).toBeInTheDocument();
    expect(screen.getByText(/Nothing is reserved yet/)).toBeInTheDocument();
    expect(api.getMatch).toHaveBeenCalledWith(MATCH_ID);
  });

  it('says plainly when a swap is no longer available', async () => {
    api.getMatch.mockRejectedValue(new ApiError(404, 'NOT_FOUND', 'Not found.'));
    renderAt(`/matches/${MATCH_ID}`);
    const alert = await screen.findByRole('alert');
    expect(alert).toHaveTextContent('This swap is no longer available.');
    expect(within(alert).getByRole('link', { name: 'See your other swaps' })).toHaveAttribute('href', '/matches');
  });

  it('renders reader text as text, never as HTML', async () => {
    const match = threeWay();
    match.legs[1].book = book('c2', '<img src=x onerror=alert(1)>');
    api.getMatch.mockResolvedValue(match);
    const { container } = renderAt(`/matches/${MATCH_ID}`);
    expect(await screen.findByText('<img src=x onerror=alert(1)>')).toBeInTheDocument();
    expect(container.querySelector('img')).toBeNull();
  });
});
