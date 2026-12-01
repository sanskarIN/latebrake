#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct ControlPerformanceBudget final
{
    std::size_t MaximumBindingsScannedPerEvent = MaximumBindings;
    std::size_t MaximumDiagnosticsPerReview = MaximumBindings;
    std::size_t MaximumJournalEntries = 1024;
    std::size_t MaximumTraceFrames = 2048;
    double MaximumDispatchBudgetMs = 0.50;
    double MaximumReviewBudgetMs = 5.0;
    bool AllowHeapAllocationDuringProfileEdit = true;
    bool AllowHeapAllocationDuringInputDispatch = false;

    [[nodiscard]] bool Valid() const noexcept
    {
        return MaximumBindingsScannedPerEvent >= 1 && MaximumBindingsScannedPerEvent <= 1024 &&
               MaximumDiagnosticsPerReview >= 1 && MaximumDiagnosticsPerReview <= 1024 &&
               MaximumJournalEntries >= 64 && MaximumJournalEntries <= 16384 &&
               MaximumTraceFrames >= 64 && MaximumTraceFrames <= 32768 &&
               Finite(MaximumDispatchBudgetMs) && MaximumDispatchBudgetMs > 0.0 &&
               MaximumDispatchBudgetMs <= 10.0 && Finite(MaximumReviewBudgetMs) &&
               MaximumReviewBudgetMs > 0.0 && MaximumReviewBudgetMs <= 100.0;
    }
};

struct PerformanceObservation final
{
    double DispatchMs = 0.0;
    double ReviewMs = 0.0;
    std::size_t BindingsScanned = 0;
    std::size_t DiagnosticsProduced = 0;
    bool HeapAllocationObservedDuringDispatch = false;
    bool Valid = false;
};

struct PerformanceReview final
{
    bool DispatchWithinBudget = false;
    bool ReviewWithinBudget = false;
    bool BindingScanWithinBudget = false;
    bool DiagnosticsWithinBudget = false;
    bool AllocationPolicyMet = false;
    std::size_t Violations = 0;
    double DispatchUtilization = 0.0;
    double ReviewUtilization = 0.0;
    bool Valid = false;
};

inline PerformanceReview ReviewPerformance(const PerformanceObservation& observation,
                                           ControlPerformanceBudget budget = {}) noexcept
{
    PerformanceReview review;
    if (!observation.Valid || !budget.Valid() || !Finite(observation.DispatchMs) ||
        !Finite(observation.ReviewMs) || observation.DispatchMs < 0.0 || observation.ReviewMs < 0.0)
        return review;
    review.DispatchWithinBudget = observation.DispatchMs <= budget.MaximumDispatchBudgetMs;
    review.ReviewWithinBudget = observation.ReviewMs <= budget.MaximumReviewBudgetMs;
    review.BindingScanWithinBudget = observation.BindingsScanned <= budget.MaximumBindingsScannedPerEvent;
    review.DiagnosticsWithinBudget = observation.DiagnosticsProduced <= budget.MaximumDiagnosticsPerReview;
    review.AllocationPolicyMet = budget.AllowHeapAllocationDuringInputDispatch ||
                                 !observation.HeapAllocationObservedDuringDispatch;
    review.Violations = static_cast<std::size_t>(!review.DispatchWithinBudget) +
                        static_cast<std::size_t>(!review.ReviewWithinBudget) +
                        static_cast<std::size_t>(!review.BindingScanWithinBudget) +
                        static_cast<std::size_t>(!review.DiagnosticsWithinBudget) +
                        static_cast<std::size_t>(!review.AllocationPolicyMet);
    review.DispatchUtilization = observation.DispatchMs / budget.MaximumDispatchBudgetMs;
    review.ReviewUtilization = observation.ReviewMs / budget.MaximumReviewBudgetMs;
    review.Valid = true;
    return review;
}

} // namespace latebrake::controls
