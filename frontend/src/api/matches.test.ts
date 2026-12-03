import { afterEach, describe, expect, it, vi } from 'vitest';

import { getMatch, listMatches, listRecommendations } from './matches';
import { callAt, errorBody, jsonResponse, mockFetch } from './testUtils';

const MATCH_ID = 'a'.repeat(64);

afterEach(() => {
  vi.unstubAllGlobals();
});

describe('matches', () => {
  it('lists your swaps with paging and credentials', async () => {
    const fetchMock = mockFetch(jsonResponse(200, { data: { items: [], page: 2, pageSize: 10, total: 0 } }));
    await expect(listMatches({ page: 2, pageSize: 10 })).resolves.toEqual({ items: [], page: 2, pageSize: 10, total: 0 });
    const { url, init } = callAt(fetchMock);
    expect(url).toBe('/api/matches?page=2&pageSize=10');
    expect(init.credentials).toBe('include');
  });

  it('gets one swap by id', async () => {
    const fetchMock = mockFetch(jsonResponse(200, { data: { id: MATCH_ID } }));
    await expect(getMatch(MATCH_ID)).resolves.toEqual({ id: MATCH_ID });
    expect(callAt(fetchMock).url).toBe(`/api/matches/${MATCH_ID}`);
  });

  it('refuses ids that cannot be swap ids without calling the server', async () => {
    const fetchMock = mockFetch();
    await expect(getMatch('../users/me')).rejects.toMatchObject({ status: 404, code: 'NOT_FOUND' });
    expect(fetchMock).not.toHaveBeenCalled();
  });

  it('passes a 404 from the server through', async () => {
    mockFetch(jsonResponse(404, errorBody('NOT_FOUND', 'This swap is no longer available.')));
    await expect(getMatch(MATCH_ID)).rejects.toMatchObject({ status: 404, message: 'This swap is no longer available.' });
  });

  it('lists recommendations', async () => {
    const fetchMock = mockFetch(jsonResponse(200, { data: { items: [], page: 1, pageSize: 6, total: 0 } }));
    await listRecommendations({ pageSize: 6 });
    expect(callAt(fetchMock).url).toBe('/api/recommendations?pageSize=6');
  });
});
