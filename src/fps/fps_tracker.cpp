// Game FPS capture built on Intel PresentMon's PresentData library.
// See fps_tracker.h for the public contract.

#include "fps_tracker.h"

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

constexpr wchar_t kSessionName[]       = L"FPSOverlay_PresentMon";
constexpr wchar_t kLegacySessionName[] = L"FPSOverlay_ETW";  // v1.x session name

// Sliding window used for the FPS value, and how long a silent target keeps its value.
constexpr double kWindowSeconds = 1.0;
constexpr auto   kStaleAfter    = std::chrono::milliseconds(1500);
constexpr auto   kPollInterval  = std::chrono::milliseconds(100);

std::unique_ptr<PMTraceConsumer> g_consumer;
std::unique_ptr<PMTraceSession>  g_session;
std::thread g_traceThread;     // runs ProcessTrace() — PresentData's ETW event callbacks
std::thread g_analysisThread;  // dequeues completed presents and computes FPS

std::atomic<bool>     g_running{false};
std::atomic<uint32_t> g_targetPid{0};
std::atomic<bool>     g_resetRequested{false};
std::atomic<float>    g_fps{0.0f};

void AnalysisLoop()
{
    SetThreadDescription(GetCurrentThread(), L"FPSOverlay FPS analysis");

    const double qpcFreq = (double)g_session->mTimestampFrequency.QuadPart;
    const uint64_t windowTicks = (uint64_t)(kWindowSeconds * qpcFreq);

    uint32_t trackedPid = 0;
    // PresentStartTime history per swap chain of the target process. Games may own
    // several swap chains (launcher UI, tool windows); the busiest one is the game view.
    std::unordered_map<uint64_t, std::deque<uint64_t>> chains;
    auto lastPresentSeen = std::chrono::steady_clock::now();

    std::vector<std::shared_ptr<PresentEvent>> presents;
    std::vector<ProcessEvent> processEvents;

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
            g_fps.store(0.0f, std::memory_order_relaxed);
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
            chains.clear();
            g_fps.store(0.0f, std::memory_order_relaxed);
            continue;
        }

        // Trim every chain to the window ending at its newest present; pick the busiest.
        const std::deque<uint64_t>* best = nullptr;
        for (auto it = chains.begin(); it != chains.end();) {
            auto& times = it->second;
            const uint64_t newest = times.back();
            while (!times.empty() && newest - times.front() > windowTicks) times.pop_front();
            if (times.empty()) { it = chains.erase(it); continue; }
            if (!best || times.size() > best->size()) best = &times;
            ++it;
        }

        float value = 0.0f;
        if (best && best->size() >= 2) {
            const double span = (double)(best->back() - best->front()) / qpcFreq;
            if (span > 0.0) value = (float)((double)(best->size() - 1) / span);
        }
        g_fps.store(value, std::memory_order_relaxed);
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

    // A session left behind by a crashed instance (this or a v1.x build) blocks StartTrace.
    StopNamedTraceSession(kLegacySessionName);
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
    g_fps.store(0.0f);
    g_running.store(true, std::memory_order_release);

    const TRACEHANDLE traceHandle = g_session->mTraceHandle;
    g_traceThread = std::thread([traceHandle]() {
        SetThreadDescription(GetCurrentThread(), L"FPSOverlay ETW consumer");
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
    g_fps.store(0.0f);
}

bool IsRunning() { return g_running.load(std::memory_order_acquire); }

void SetTargetPid(uint32_t pid) { g_targetPid.store(pid, std::memory_order_relaxed); }

void Reset()
{
    g_resetRequested.store(true);
    g_fps.store(0.0f, std::memory_order_relaxed);
}

float GetFps() { return g_fps.load(std::memory_order_relaxed); }

} // namespace fps
