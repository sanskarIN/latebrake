#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <thread>
#include <type_traits>
#include <vector>

namespace LateBrake::PhysicsResearch {
// Independent offline scenarios only. Evaluators must be reentrant, pure
// with respect to other scenarios, and noexcept. No engine objects or shared
// mutable random generator may be captured. Reduction remains in index order.
template<class T> struct ScenarioOutcome {
    bool valid=false;
    T value{};
};
template<class T,std::size_t N> struct ScenarioBatch {
    bool valid=false;
    std::size_t firstFailed=N;
    std::size_t workersUsed=0;
    std::array<ScenarioOutcome<T>,N> results{};
};
// One bounded thread group per batch, never one thread per simulation tick.
// All slots are evaluated, even after a scenario failure; this makes the
// first failed index independent of worker scheduling. Creation failure
// discards the entire candidate batch after joining any started workers.
template<class T,class S,std::size_t N,class Evaluate>
ScenarioBatch<T,N> RunParallelScenarios(const std::array<S,N>& scenarios,
    std::size_t requestedWorkers,const Evaluate& evaluate) noexcept {
    static_assert(N>0&&N<=4096);
    static_assert(std::is_nothrow_default_constructible_v<T>);
    static_assert(std::is_nothrow_move_assignable_v<T>);
    static_assert(std::is_nothrow_move_constructible_v<T>);
    static_assert(std::is_nothrow_invocable_r_v<ScenarioOutcome<T>,const Evaluate&,const S&,std::size_t>);
    if(requestedWorkers==0||requestedWorkers>64)return {};
    ScenarioBatch<T,N> out{};
    const auto count=std::min(requestedWorkers,N);
    std::atomic<std::size_t> cursor{0};
    const auto worker=[&]() noexcept {
        for(;;){
            const auto i=cursor.fetch_add(1,std::memory_order_relaxed);
            if(i>=N)break;
            out.results[i]=evaluate(scenarios[i],i);
        }
    };
    try {
        // The caller participates. jthread destruction joins before reading
        // results; every worker writes exclusively to its claimed index.
        std::vector<std::jthread> threads;
        threads.reserve(count-1);
        for(std::size_t i=1;i<count;++i)threads.emplace_back(worker);
        worker();
    }catch(...){return {};}
    out.workersUsed=count;
    for(std::size_t i=0;i<N;++i)if(!out.results[i].valid){out.firstFailed=i;return out;}
    out.valid=true;
    return out;
}
} // namespace LateBrake::PhysicsResearch
