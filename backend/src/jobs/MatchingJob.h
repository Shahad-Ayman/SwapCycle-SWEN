#pragma once

// Periodic matching run.
//
// Every run takes a fresh snapshot of available books and open wish lists,
// finds every 2- and 3-way swap, records each one once (by dedupe key),
// closes swaps that no longer exist, and tells each participant about a swap
// they have not heard about yet ("a new suitable swap was found").
// Runs never overlap; a run that is still going when the next is due is skipped.

#include <drogon/utils/coroutine.h>

#include <atomic>
#include <chrono>
#include <memory>

#include "modules/matching/MatchingRepository.h"
#include "modules/matching/MatchingService.h"

namespace swapcycle::jobs {

// Delivers "new suitable swap" notices. The notifications module provides the
// real implementation; until then LoggingMatchNotifier logs one line per notice, without names or ids.
class MatchNotifier {
public:
    virtual ~MatchNotifier() = default;
    virtual void newMatch(const matching::MatchNotice& notice) = 0;
};

class LoggingMatchNotifier final : public MatchNotifier {
public:
    void newMatch(const matching::MatchNotice& notice) override;
};

struct MatchingRunResult {
    std::size_t swapsFound = 0;
    int swapsClosed = 0;
    std::size_t readersNotified = 0;
};

class MatchingJob : public std::enable_shared_from_this<MatchingJob> {
public:
    MatchingJob(std::shared_ptr<matching::MatchingService> service,
                std::shared_ptr<matching::MatchingRepository> repository, std::shared_ptr<MatchNotifier> notifier,
                std::chrono::seconds interval = std::chrono::minutes(5));

    // Schedules runs on Drogon's main loop: once shortly after start-up, then every interval.
    void start();

    // One complete run. Public so tests and an admin task can run it directly.
    drogon::Task<MatchingRunResult> runOnce();

private:
    void trigger();

    std::shared_ptr<matching::MatchingService> service_;
    std::shared_ptr<matching::MatchingRepository> repository_;
    std::shared_ptr<MatchNotifier> notifier_;
    std::chrono::seconds interval_;
    std::atomic<bool> running_{false};
};

}  // namespace swapcycle::jobs
