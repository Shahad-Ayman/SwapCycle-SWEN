#include "MatchingJob.h"

#include <drogon/HttpAppFramework.h>
#include <trantor/utils/Logger.h>

#include <utility>

namespace swapcycle::jobs {

void LoggingMatchNotifier::newMatch(const matching::MatchNotice& notice) {
    // No names, e-mail addresses or book titles in the log.
    LOG_INFO << "Matching: new " << notice.size << "-way swap for a reader (notifications module not connected)";
}

MatchingJob::MatchingJob(std::shared_ptr<matching::MatchingService> service,
                         std::shared_ptr<matching::MatchingRepository> repository,
                         std::shared_ptr<MatchNotifier> notifier, std::chrono::seconds interval)
    : service_(std::move(service)),
      repository_(std::move(repository)),
      notifier_(std::move(notifier)),
      interval_(interval) {}

void MatchingJob::start() {
    auto self = shared_from_this();
    auto* loop = drogon::app().getLoop();
    loop->runAfter(10.0, [self] { self->trigger(); });
    loop->runEvery(static_cast<double>(interval_.count()), [self] { self->trigger(); });
}

void MatchingJob::trigger() {
    if (running_.exchange(true)) {
        LOG_WARN << "Matching: previous run still going; skipping this one";
        return;
    }
    drogon::async_run([self = shared_from_this()]() -> drogon::Task<> {
        try {
            const auto result = co_await self->runOnce();
            LOG_INFO << "Matching: " << result.swapsFound << " swaps, " << result.swapsClosed << " closed, "
                     << result.readersNotified << " readers notified";
        } catch (const std::exception& error) {
            LOG_ERROR << "Matching run failed: " << error.what();
        }
        self->running_ = false;
    });
}

drogon::Task<MatchingRunResult> MatchingJob::runOnce() {
    MatchingRunResult result;
    const auto startedAt = co_await repository_->currentTime();
    auto cycles = co_await service_->findAllCycles();
    result.swapsFound = cycles.size();
    for (auto& cycle : cycles) co_await repository_->recordCycle(std::move(cycle));
    // Anything not seen in this run no longer exists (a book was withdrawn or
    // reserved, or a wish ticked off).
    result.swapsClosed = co_await repository_->closeNotSeenSince(startedAt);
    const auto notices = co_await repository_->claimUnnotified();
    for (const auto& notice : notices) notifier_->newMatch(notice);
    result.readersNotified = notices.size();
    co_return result;
}

}  // namespace swapcycle::jobs
