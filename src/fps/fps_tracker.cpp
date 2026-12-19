// Game FPS capture built on Intel PresentMon's PresentData library.
// See fps_tracker.h for the public contract.

#include "fps/fps_tracker.h"

#include "PresentData/PresentMonTraceConsumer.hpp"
#include "PresentData/PresentMonTraceSession.hpp"

#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "tdh.lib")  // PresentData decodes event payloads with TDH

namespace fps {
namespace {

constexpr wchar_t kSessionName[] = L"FPSHayavite_PresentMon";

// FPS window, frame-time averaging window, how long a silent target keeps its values, and
// how many frame times the graph shows.
constexpr double kFpsWindowSeconds    = 1.0;
constexpr double kRecentWindowSeconds = 0.25;
constexpr auto   kStaleAfter          = std::chrono::milliseconds(1500);
constexpr auto   kPollInterval        = std::chrono::milliseconds(100);
constexpr size_t kGraphFrames         = 240;

std::unique_ptr<PMTraceConsumer> g_consumer;
std::unique_ptr<PMTraceSession>  g_session;
std::thread g_traceThread;     // runs ProcessTrace(): PresentData's event callbacks
std::thread g_analysisThread;  // dequeues completed presents and computes the statistics

std::atomic<bool>     g_running{false};
std::atomic<uint32_t> g_targetPid{0};
std::atomic<bool>     g_resetRequested{false};
std::atomic<int>      g_lowsWindowSeconds{30};

std::mutex         g_statsMutex;  // guards the two values below
FrameStats         g_stats;
std::vector<float> g_graph;

void Publish(const FrameStats& s, const std::vector<float>* graph)
{
    std::lock_guard<std::mutex> lock(g_statsMutex);
    g_stats = s;
    if (graph) g_graph = *graph;
    else g_graph.clear();
}

void AnalysisLoop()
{
    SetThreadDescription(GetCurrentThread(), L"FPSHayavite FPS analysis");

    const double qpcFreq = (double)g_session->mTimestampFrequency.QuadPart;
    const uint64_t fpsWindowTicks = (uint64_t)(kFpsWindowSeconds * qpcFreq);
    const uint64_t recentTicks = (uint64_t)(kRecentWindowSeconds * qpcFreq);

    uint32_t trackedPid = 0;
    // PresentStartTime history per swap chain of the target process (see frame_window.h).
    ChainHistory chains;
    auto lastPresentSeen = std::chrono::steady_clock::now();

    std::vector<std::shared_ptr<PresentEvent>> presents;
    std::vector<ProcessEvent> processEvents;
    std::vector<float> graph;

    while (g_running.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(kPollInterval);

        // Follow the target process (PresentData drops other processes' presents early).
        const uint32_t wantPid = g_targetPid.load(std::memory_order_relaxed);
        const bool resetRequested = g_resetRequested.exchange(false);
        const bool targetChanged = wantPid != trackedPid;
        if (targetChanged) {
            if (trackedPid != 0) g_consumer->RemoveTrackedProcessForFiltering(trackedPid);
            if (wantPid != 0)    g_consumer->AddTrackedProcessForFiltering(wantPid);
            trackedPid = wantPid;
        }
        if (targetChanged || resetRequested) {
            chains.clear();
            Publish(FrameStats{}, nullptr);
        }

        presents.clear();
        processEvents.clear();
        g_consumer->DequeuePresentEvents(presents);
        g_consumer->DequeueProcessEvents(processEvents);  // not used; keep the queue drained

        bool sawPresent = false;
        for (const auto& p : presents) {
            // Same rule as PresentMon's own output: ignore failed and lost presents.
            if (p->IsLost || p->PresentFailed) continue;
            if (trackedPid == 0 || p->ProcessId != trackedPid) continue;
            chains[p->SwapChainAddress].push_back(p->PresentStartTime);
            sawPresent = true;
        }

        const auto now = std::chrono::steady_clock::now();
        if (sawPresent) lastPresentSeen = now;

        if (chains.empty() || now - lastPresentSeen > kStaleAfter) {
            // Paused, minimized or loading: show nothing, and start the lows afresh afterwards
            // so a long gap is not counted as one huge frame.
            chains.clear();
            Publish(FrameStats{}, nullptr);
            continue;
        }

        const uint64_t keepTicks = (uint64_t)(g_lowsWindowSeconds.load(std::memory_order_relaxed) * qpcFreq);
        TrimChains(chains, keepTicks);
        const auto* busiest = BusiestChain(chains, fpsWindowTicks);
        if (!busiest) {
            Publish(FrameStats{}, nullptr);
            continue;
        }
        const FrameStats stats = ComputeFrameStats(*busiest, fpsWindowTicks, recentTicks, qpcFreq);
        RecentFrameTimesMs(*busiest, kGraphFrames, qpcFreq, graph);
        Publish(stats, &graph);
    }
}

} // namespace
bool Start()
{
    if (g_running.load()) return true;

    auto consumer = std::make_unique<PMTraceConsumer>();
    consumer->mTrackDisplay      = true;   // needed to resolve each present's final state
    consumer->mTrackGPU          = false;
    consumer->mTrackGPUVideo     = false;
    consumer->mTrackInput        = false;
    consumer->mTrackFrameType    = false;
    consumer->mFilteredProcessIds = true;  // only the target process is analysed

    auto session = std::make_unique<PMTraceSession>();
    session->mPMConsumer = consumer.get();

    // A session left behind by a crashed instance blocks StartTrace.
    ULONG status = session->Start(nullptr, kSessionName);
    if (status == ERROR_ALREADY_EXISTS) {
        StopNamedTraceSession(kSessionName);
        status = session->Start(nullptr, kSessionName);
    }
    if (status != ERROR_SUCCESS) return false;

    // Allow presents to wait up to 2 s for late events before being reported (PresentMon default).
    consumer->mDeferralTimeLimit = (uint64_t)session->mTimestampFrequency.QuadPart * 2;

    g_consumer = std::move(consumer);
    g_session  = std::move(session);
    Publish(FrameStats{}, nullptr);
    g_running.store(true, std::memory_order_release);

    const TRACEHANDLE traceHandle = g_session->mTraceHandle;
    g_traceThread = std::thread([traceHandle]() {
        SetThreadDescription(GetCurrentThread(), L"FPSHayavite trace consumer");
        TRACEHANDLE h = traceHandle;
        ProcessTrace(&h, 1, nullptr, nullptr);  // returns once the session is closed
    });
    g_analysisThread = std::thread(AnalysisLoop);
    return true;
}

void Stop()
{
    if (!g_running.exchange(false)) return;

    if (g_analysisThread.joinable()) g_analysisThread.join();
    g_session->Stop();  // closes the trace, which makes ProcessTrace() return
    if (g_traceThread.joinable()) g_traceThread.join();

    g_session.reset();
    g_consumer.reset();
    Publish(FrameStats{}, nullptr);
}

bool IsRunning() { return g_running.load(std::memory_order_acquire); }

void SetTargetPid(uint32_t pid) { g_targetPid.store(pid, std::memory_order_relaxed); }

void Reset()
{
    g_resetRequested.store(true);
    Publish(FrameStats{}, nullptr);
}

void SetLowsWindowSeconds(int seconds)
{
    if (seconds < 5) seconds = 5;
    if (seconds > 120) seconds = 120;
    g_lowsWindowSeconds.store(seconds, std::memory_order_relaxed);
}

FrameStats GetStats()
{
    std::lock_guard<std::mutex> lock(g_statsMutex);
    return g_stats;
}

float GetFps() { return GetStats().fps; }

void GetFrameTimeHistory(std::vector<float>& out)
{
    std::lock_guard<std::mutex> lock(g_statsMutex);
    out = g_graph;
}

} // namespace fps