#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "printers/print_job.h"
#include "printers/protocols.h"
#include "transport/fake_transport.h"

namespace {

int g_checks = 0;
int g_failed = 0;

#define CHECK(cond)                                                             \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(cond)) {                                                          \
            ++g_failed;                                                         \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                       \
    } while (0)

using Clock = std::chrono::steady_clock;

void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

bool waitUntilDone(PrintWorker& worker, int timeout_ms) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    while (Clock::now() < deadline) {
        if (!worker.isRunning()) {
            return true;
        }
        sleep_ms(2);
    }
    return !worker.isRunning();
}

DeviceRecord demoDevice(protocols::PrinterKind kind) {
    DeviceRecord device;
    device.demo = true;
    device.kind = kind;
    if (kind == protocols::PrinterKind::FicheroD11s) {
        device.id = "demo-d11s";
        device.name = "Fichero D11S";
        device.address = "demo:00:00:00:00:01";
    } else {
        device.id = "demo-cat";
        device.name = "Cat GT01";
        device.address = "demo:00:00:00:00:02";
    }
    device.transport = "Demo";
    return device;
}

MonoBitmap makePage(int width, int height) {
    MonoBitmap page;
    page.resize(width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (((x / 5) + (y / 3)) % 2 == 0) {
                page.set(x, y);
            }
        }
    }
    return page;
}

bool endsWith(const std::vector<uint8_t>& data, const std::vector<uint8_t>& suffix) {
    if (suffix.size() > data.size()) {
        return false;
    }
    return std::equal(suffix.begin(), suffix.end(), data.end() - static_cast<long>(suffix.size()));
}

void testFicheroSuccess() {
    FakeTransport transport;
    std::string error;
    CHECK(transport.connect(demoDevice(protocols::PrinterKind::FicheroD11s), error));

    MonoBitmap page = makePage(96, 8);
    PrintWorker worker;
    CHECK(worker.start(&transport, protocols::PrinterKind::FicheroD11s, {page}, 2, 1, 0, error));
    CHECK(waitUntilDone(worker, 4000));
    worker.join();
    CHECK(worker.state() == JobState::Done);
    CHECK(worker.percent() == 100);
    CHECK(worker.pages() == 2);
    CHECK(worker.page() == 2);
    CHECK(worker.error().empty());
    const protocols::PrintJob expected =
        protocols::buildJob(protocols::PrinterKind::FicheroD11s, {page}, 2, 1, 0);
    CHECK(transport.sentBytes() == expected.data);
}

void testCatSuccess() {
    FakeTransport transport;
    std::string error;
    CHECK(transport.connect(demoDevice(protocols::PrinterKind::Cat), error));
    MonoBitmap page = makePage(384, 3);
    PrintWorker worker;
    CHECK(worker.start(&transport, protocols::PrinterKind::Cat, {page}, 2, 2, 0, error));
    CHECK(waitUntilDone(worker, 4000));
    worker.join();
    CHECK(worker.state() == JobState::Done);
    CHECK(worker.percent() == 100);
    CHECK(worker.pages() == 2);
    CHECK(worker.page() == 2);
    const protocols::PrintJob expected = protocols::buildJob(protocols::PrinterKind::Cat, {page}, 2, 2, 0);
    CHECK(transport.sentBytes() == expected.data);
}

void testRenderedJob() {
    FakeTransport transport;
    std::string error;
    CHECK(transport.connect(demoDevice(protocols::PrinterKind::FicheroD11s), error));

    std::vector<MonoBitmap> rendered = {makePage(96, 4), makePage(96, 6)};
    bool called = false;
    PrintWorker worker;
    RenderCallback render = [&](std::vector<MonoBitmap>& pages, std::string&) {
        called = true;
        pages = rendered;
        return true;
    };
    CHECK(worker.startRendered(&transport, protocols::PrinterKind::FicheroD11s, render, 3, 2, 1, error));
    CHECK(waitUntilDone(worker, 4000));
    worker.join();
    CHECK(called);
    CHECK(worker.state() == JobState::Done);
    CHECK(worker.pages() == 6);
    CHECK(worker.page() == 6);
    CHECK(worker.percent() == 100);
    const protocols::PrintJob expected =
        protocols::buildJob(protocols::PrinterKind::FicheroD11s, rendered, 3, 2, 1);
    CHECK(transport.sentBytes() == expected.data);

    PrintWorker failing;
    RenderCallback boom = [](std::vector<MonoBitmap>&, std::string& render_error) {
        render_error = "boom";
        return false;
    };
    CHECK(failing.startRendered(&transport, protocols::PrinterKind::FicheroD11s, boom, 1, 1, 0, error));
    CHECK(waitUntilDone(failing, 2000));
    failing.join();
    CHECK(failing.state() == JobState::Error);
    CHECK(failing.error() == "render failed: boom");

    PrintWorker empty_render;
    RenderCallback empty = [](std::vector<MonoBitmap>&, std::string&) { return true; };
    CHECK(empty_render.startRendered(&transport, protocols::PrinterKind::FicheroD11s, empty, 1, 1, 0, error));
    CHECK(waitUntilDone(empty_render, 2000));
    empty_render.join();
    CHECK(empty_render.state() == JobState::Error);
    CHECK(empty_render.error() == "render failed: no pages");

    PrintWorker bad;
    CHECK(!bad.startRendered(&transport, protocols::PrinterKind::FicheroD11s, RenderCallback(), 1, 1, 0, error));
    CHECK(error == "nothing to print");
}

void testProgress() {
    FakeTransport transport(FakeFaults{static_cast<size_t>(-1), false, false, 10});
    std::string error;
    CHECK(transport.connect(demoDevice(protocols::PrinterKind::FicheroD11s), error));
    MonoBitmap page = makePage(96, 300);
    PrintWorker worker;
    CHECK(worker.start(&transport, protocols::PrinterKind::FicheroD11s, {page}, 3, 1, 0, error));

    bool saw_percent = false;
    bool saw_page = false;
    int last_percent = 0;
    const auto deadline = Clock::now() + std::chrono::milliseconds(4000);
    while (Clock::now() < deadline && worker.isRunning()) {
        const int percent = worker.percent();
        if (percent > 0 && percent < 100) {
            saw_percent = true;
        }
        if (worker.pages() == 3 && worker.page() == 1) {
            saw_page = true;
        }
        CHECK(percent >= last_percent);
        last_percent = percent;
        sleep_ms(1);
    }
    worker.join();
    CHECK(saw_percent);
    CHECK(saw_page);
    CHECK(worker.state() == JobState::Done);
    CHECK(worker.percent() == 100);
    CHECK(worker.pages() == 3);
    CHECK(worker.page() == 3);
}

void testCancelDuringWrite() {
    FakeTransport transport(FakeFaults{static_cast<size_t>(-1), false, false, 15});
    std::string error;
    CHECK(transport.connect(demoDevice(protocols::PrinterKind::FicheroD11s), error));
    MonoBitmap page = makePage(96, 300);
    PrintWorker worker;
    CHECK(worker.start(&transport, protocols::PrinterKind::FicheroD11s, {page}, 1, 1, 0, error));
    sleep_ms(25);
    worker.cancel();
    CHECK(waitUntilDone(worker, 2000));
    worker.join();
    CHECK(worker.state() == JobState::Cancelled);
    CHECK(worker.percent() < 100);
    CHECK(worker.error().empty());
    const protocols::Bytes stop = protocols::stopCommand(protocols::PrinterKind::FicheroD11s);
    CHECK(endsWith(transport.sentBytes(), stop));
    CHECK(transport.sentBytes().size() > stop.size());
}

void testWriteError() {
    FakeTransport transport(FakeFaults{100, false, false, 0});
    std::string error;
    CHECK(transport.connect(demoDevice(protocols::PrinterKind::FicheroD11s), error));
    MonoBitmap page = makePage(96, 40);
    PrintWorker worker;
    CHECK(worker.start(&transport, protocols::PrinterKind::FicheroD11s, {page}, 1, 1, 0, error));
    CHECK(waitUntilDone(worker, 2000));
    worker.join();
    CHECK(worker.state() == JobState::Error);
    CHECK(worker.error().find("write failed:") == 0);
    CHECK(transport.sentBytes().size() <= 100);
    CHECK(worker.percent() < 100);
}

void testPreconditionsAndRestart() {
    std::string error;
    MonoBitmap page = makePage(96, 4);
    PrintWorker worker;
    CHECK(!worker.start(nullptr, protocols::PrinterKind::FicheroD11s, {page}, 1, 1, 0, error));
    CHECK(error == "printer not connected");

    FakeTransport disconnected;
    error.clear();
    CHECK(!worker.start(&disconnected, protocols::PrinterKind::FicheroD11s, {page}, 1, 1, 0, error));
    CHECK(error == "printer not connected");

    FakeTransport transport(FakeFaults{static_cast<size_t>(-1), false, false, 20});
    CHECK(transport.connect(demoDevice(protocols::PrinterKind::FicheroD11s), error));
    error.clear();
    CHECK(!worker.start(&transport, protocols::PrinterKind::FicheroD11s, {}, 1, 1, 0, error));
    CHECK(error == "nothing to print");

    MonoBitmap big = makePage(96, 100);
    error.clear();
    CHECK(worker.start(&transport, protocols::PrinterKind::FicheroD11s, {big}, 1, 1, 0, error));
    sleep_ms(10);
    error.clear();
    CHECK(worker.state() == JobState::Running);
    CHECK(worker.isRunning());
    CHECK(!worker.start(&transport, protocols::PrinterKind::FicheroD11s, {page}, 1, 1, 0, error));
    CHECK(error == "print job already running");
    worker.cancel();
    CHECK(waitUntilDone(worker, 2000));
    worker.join();
    CHECK(worker.state() == JobState::Cancelled);

    FakeTransport fast;
    CHECK(fast.connect(demoDevice(protocols::PrinterKind::FicheroD11s), error));
    error.clear();
    CHECK(worker.start(&fast, protocols::PrinterKind::FicheroD11s, {page}, 1, 1, 0, error));
    CHECK(waitUntilDone(worker, 2000));
    worker.join();
    CHECK(worker.state() == JobState::Done);
    CHECK(worker.error().empty());
}

void testNoResponseStillDone() {
    FakeTransport transport(FakeFaults{static_cast<size_t>(-1), false, true, 0});
    std::string error;
    CHECK(transport.connect(demoDevice(protocols::PrinterKind::FicheroD11s), error));
    MonoBitmap page = makePage(96, 2);
    PrintWorker worker;
    CHECK(worker.start(&transport, protocols::PrinterKind::FicheroD11s, {page}, 1, 1, 0, error));
    CHECK(waitUntilDone(worker, 2000));
    worker.join();
    CHECK(worker.state() == JobState::Done);
    CHECK(worker.percent() == 100);
    CHECK(worker.error().empty());
}

}  // namespace

int main() {
    testFicheroSuccess();
    testCatSuccess();
    testRenderedJob();
    testProgress();
    testCancelDuringWrite();
    testWriteError();
    testPreconditionsAndRestart();
    testNoResponseStillDone();
    std::printf("test_print_job: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
