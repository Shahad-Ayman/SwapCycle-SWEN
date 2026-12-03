// Suggested swaps (2- and 3-way) and book recommendations.
import { api, ApiError, seg } from './client';
import type { Match, MatchPage, PageParams, RecommendationPage } from './types';

const MATCH_ID = /^[0-9a-f]{64}$/;

/** Your suggested swaps, best first. */
export function listMatches(params: PageParams = {}, signal?: AbortSignal): Promise<MatchPage> {
  return api.get<MatchPage>('/matches', { query: params, signal });
}

/**
 * One of your suggested swaps. The server answers 404 when the swap no longer
 * exists or you are not part of it; an id that cannot be a swap id is refused
 * here without a request.
 */
export function getMatch(matchId: string, signal?: AbortSignal): Promise<Match> {
  if (!MATCH_ID.test(matchId)) {
    return Promise.reject(new ApiError(404, 'NOT_FOUND', 'This swap is no longer available.'));
  }
  return api.get<Match>(`/matches/${seg(matchId)}`, { signal });
}

/** Books you might like, with the reasons each was picked. */
export function listRecommendations(params: PageParams = {}, signal?: AbortSignal): Promise<RecommendationPage> {
  return api.get<RecommendationPage>('/recommendations', { query: params, signal });
}
