#include "printers/print_job.h"

#include <algorithm>

#include "platform/log.h"

namespace {

bool writeAll(ITransport* transport, const uint8_t* data, size_t size, int chunk_size, int timeout_ms,
              std::atomic<bool>& cancel, std::atomic<int>& percent, std::atomic<int>& page, int total_pages,
              size_t total, std::string& error) {
    size_t offset = 0;
    while (offset < size) {
        if (cancel.load()) {
            return false;
        }
        const size_t chunk = std::min(static_cast<size_t>(chunk_size), size - offset);
        if (!transport->write(data + offset, chunk, timeout_ms, error)) {
            return false;
        }
        offset += chunk;
        if (total > 0) {
            const int done = static_cast<int>((offset * 100) / total);
            percent.store(std::min(99, done));
            if (total_pages > 0) {
                page.store(std::min(total_pages, 1 + done * (total_pages - 1) / 100));
            }
        }
    }
    return true;
}

}  // namespace

PrintWorker::PrintWorker() = default;

PrintWorker::~PrintWorker() {
    cancel();
    join();
}

bool PrintWorker::start(ITransport* transport, protocols::PrinterKind kind, const std::vector<MonoBitmap>& pages,
                        int copies, int density, int paper_type, std::string& error) {
    if (state_.load() == JobState::Running) {
        error = "print job already running";
        return false;
    }
    join();
    if (transport == nullptr || !transport->isConnected()) {
        error = "printer not connected";
        return false;
    }
    if (pages.empty()) {
        error = "nothing to print";
        return false;
    }
    const std::vector<MonoBitmap> copy = pages;
    startThread(transport, kind,
                [copy](std::vector<MonoBitmap>& out, std::string&) {
                    out = copy;
                    return true;
                },
                copies, density, paper_type);
    return true;
}

bool PrintWorker::startRendered(ITransport* transport, protocols::PrinterKind kind, RenderCallback render, int copies,
                                int density, int paper_type, std::string& error) {
    if (state_.load() == JobState::Running) {
        error = "print job already running";
        return false;
    }
    join();
    if (transport == nullptr || !transport->isConnected()) {
        error = "printer not connected";
        return false;
    }
    if (!render) {
        error = "nothing to print";
        return false;
    }
    startThread(transport, kind, std::move(render), std::max(1, copies), density, paper_type);
    return true;
}

void PrintWorker::startThread(ITransport* transport, protocols::PrinterKind kind, RenderCallback render, int copies,
                              int density, int paper_type) {
    transport_ = transport;
    cancel_.store(false);
    percent_.store(0);
    page_.store(0);
    pages_.store(0);
    {
        std::lock_guard<std::mutex> lock(error_mutex_);
        error_.clear();
    }
    state_.store(JobState::Running);
    thread_ = std::thread(&PrintWorker::run, this, kind, std::move(render), copies, density, paper_type);
}

void PrintWorker::cancel() {
    if (state_.load() == JobState::Running) {
        cancel_.store(true);
    }
}

void PrintWorker::join() {
    if (thread_.joinable()) {
        thread_.join();
    }
}

bool PrintWorker::isRunning() const {
    return state_.load() == JobState::Running;
}

std::string PrintWorker::error() const {
    std::lock_guard<std::mutex> lock(error_mutex_);
    return error_;
}

void PrintWorker::finish(JobState state, const std::string& error) {
    if (!error.empty()) {
        std::lock_guard<std::mutex> lock(error_mutex_);
        error_ = error;
    }
    state_.store(state);
    if (state == JobState::Done) {
        percent_.store(100);
    }
}

void PrintWorker::run(protocols::PrinterKind kind, RenderCallback render, int copies, int density, int paper_type) {
    std::vector<MonoBitmap> pages;
    std::string render_error;
    if (cancel_.load()) {
        finish(JobState::Cancelled, "");
        return;
    }
    if (!render(pages, render_error) || pages.empty()) {
        if (cancel_.load()) {
            finish(JobState::Cancelled, "");
        } else {
            finish(JobState::Error, "render failed: " + (render_error.empty() ? "no pages" : render_error));
        }
        return;
    }
    if (cancel_.load()) {
        finish(JobState::Cancelled, "");
        return;
    }
    const int total_pages = static_cast<int>(pages.size()) * std::max(1, copies);
    pages_.store(total_pages);
    page_.store(1);

    const protocols::PrintJob job = protocols::buildJob(kind, pages, copies, density, paper_type);
    if (job.data.empty()) {
        finish(JobState::Error, "render failed: empty print job");
        return;
    }
    const int chunk_size = transport_->activeTransport() == "BLE" ? 20 : 512;
    const size_t total = job.data.size();
    std::string error;

    if (!writeAll(transport_, job.data.data(), job.data.size(), chunk_size, 5000, cancel_, percent_, page_,
                  total_pages, total, error)) {
        if (cancel_.load()) {
            std::string ignored;
            const protocols::Bytes stop = protocols::stopCommand(kind);
            transport_->write(stop.data(), stop.size(), 1000, ignored);
            finish(JobState::Cancelled, "");
        } else {
            finish(JobState::Error, "write failed: " + error);
        }
        return;
    }
    if (cancel_.load()) {
        std::string ignored;
        const protocols::Bytes stop = protocols::stopCommand(kind);
        transport_->write(stop.data(), stop.size(), 1000, ignored);
        finish(JobState::Cancelled, "");
        return;
    }
    page_.store(std::max(1, total_pages));
    percent_.store(100);
    finish(JobState::Done, "");
    logging::info("Print job sent");
}
