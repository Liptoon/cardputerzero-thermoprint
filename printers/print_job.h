#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/bitmap.h"
#include "printers/protocols.h"
#include "transport/transport.h"

enum class JobState { Idle, Running, Done, Cancelled, Error };

using RenderCallback = std::function<bool(std::vector<MonoBitmap>& pages, std::string& error)>;

class PrintWorker {
public:
    PrintWorker();
    ~PrintWorker();

    bool start(ITransport* transport, protocols::PrinterKind kind, const std::vector<MonoBitmap>& pages, int copies,
               int density, int paper_type, std::string& error);
    bool startRendered(ITransport* transport, protocols::PrinterKind kind, RenderCallback render, int copies,
                       int density, int paper_type, std::string& error);
    void cancel();
    void join();
    bool isRunning() const;

    JobState state() const { return state_.load(); }
    int percent() const { return percent_.load(); }
    int page() const { return page_.load(); }
    int pages() const { return pages_.load(); }
    std::string error() const;

private:
    void startThread(ITransport* transport, protocols::PrinterKind kind, RenderCallback render, int copies,
                     int density, int paper_type);
    void run(protocols::PrinterKind kind, RenderCallback render, int copies, int density, int paper_type);
    void finish(JobState state, const std::string& error);

    std::thread thread_;
    ITransport* transport_ = nullptr;
    std::atomic<JobState> state_{JobState::Idle};
    std::atomic<bool> cancel_{false};
    std::atomic<int> percent_{0};
    std::atomic<int> page_{0};
    std::atomic<int> pages_{0};
    mutable std::mutex error_mutex_;
    std::string error_;
};
