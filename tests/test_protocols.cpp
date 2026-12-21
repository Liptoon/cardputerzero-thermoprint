#include <cstdio>
#include <string>
#include <vector>

#include "printers/protocols.h"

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

using Bytes = std::vector<uint8_t>;

bool equalBytes(const Bytes& a, const Bytes& b) {
    if (a == b) {
        return true;
    }
    std::fprintf(stderr, "  got %zu bytes, expected %zu bytes\n", a.size(), b.size());
    const size_t count = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < count; ++i) {
        if (a[i] != b[i]) {
            std::fprintf(stderr, "  first diff at %zu: got 0x%02X expected 0x%02X\n", i, a[i], b[i]);
            break;
        }
    }
    if (a.size() != b.size() && a.size() > count) {
        std::fprintf(stderr, "  extra byte got 0x%02X\n", a[count]);
    }
    return false;
}

void append(Bytes& out, const Bytes& data) { out.insert(out.end(), data.begin(), data.end()); }

MonoBitmap blankPage(int width, int height) {
    MonoBitmap page;
    page.resize(width, height);
    return page;
}

Bytes ficheroBlock(const MonoBitmap& page, int level, int paper) {
    Bytes out;
    append(out, {0x10, 0xFF, 0x10, 0x00, static_cast<uint8_t>(level)});
    append(out, {0x10, 0xFF, 0x84, static_cast<uint8_t>(paper)});
    append(out, Bytes(12, 0x00));
    append(out, {0x10, 0xFF, 0xFE, 0x01});
    const int height = page.height > 0 ? page.height : 1;
    append(out, {0x1D, 0x76, 0x30, 0x00, 0x0C, 0x00, static_cast<uint8_t>(height & 0xFF),
                 static_cast<uint8_t>((height >> 8) & 0xFF)});
    for (int y = 0; y < height; ++y) {
        for (int byte = 0; byte < 12; ++byte) {
            uint8_t value = 0;
            for (int bit = 0; bit < 8; ++bit) {
                if (page.get(byte * 8 + bit, y)) {
                    value |= static_cast<uint8_t>(0x80 >> bit);
                }
            }
            out.push_back(value);
        }
    }
    append(out, {0x1D, 0x0C});
    append(out, {0x10, 0xFF, 0xFE, 0x45});
    return out;
}

const Bytes kCatGetState = {0x51, 0x78, 0xA3, 0x00, 0x01, 0x00, 0x00, 0x00, 0xFF};
const Bytes kCatQuality = {0x51, 0x78, 0xA4, 0x00, 0x01, 0x00, 0x32, 0x9E, 0xFF};
const Bytes kCatEnergyNormal = {0x51, 0x78, 0xAF, 0x00, 0x02, 0x00, 0x80, 0x00, 0xB6, 0xFF};
const Bytes kCatEnergyLight = {0x51, 0x78, 0xAF, 0x00, 0x02, 0x00, 0x30, 0x00, 0xF9, 0xFF};
const Bytes kCatEnergyDark = {0x51, 0x78, 0xAF, 0x00, 0x02, 0x00, 0xFF, 0xFF, 0x24, 0xFF};
const Bytes kCatApply = {0x51, 0x78, 0xBE, 0x00, 0x01, 0x00, 0x01, 0x07, 0xFF};
const Bytes kCatLatticeStart = {0x51, 0x78, 0xA6, 0x00, 0x0B, 0x00, 0xAA, 0x55, 0x17, 0x38, 0x44, 0x5F, 0x5F, 0x5F, 0x44, 0x38, 0x2C, 0xA1, 0xFF};
const Bytes kCatFeed = {0x51, 0x78, 0xBD, 0x00, 0x01, 0x00, 0x19, 0x4F, 0xFF};
const Bytes kCatSetPaper = {0x51, 0x78, 0xA1, 0x00, 0x02, 0x00, 0x30, 0x00, 0xF9, 0xFF};
const Bytes kCatLatticeEnd = {0x51, 0x78, 0xA6, 0x00, 0x0B, 0x00, 0xAA, 0x55, 0x17, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x17, 0x11, 0xFF};
const Bytes kCatWhiteRow = {0x51, 0x78, 0xBF, 0x00, 0x04, 0x00, 0x7F, 0x7F, 0x7F, 0x03, 0xA8, 0xFF};
const Bytes kCatBlackRow = {0x51, 0x78, 0xBF, 0x00, 0x04, 0x00, 0xFF, 0xFF, 0xFF, 0x83, 0xAD, 0xFF};

Bytes catHeader(const Bytes& energy) {
    Bytes out;
    append(out, kCatGetState);
    append(out, kCatQuality);
    append(out, energy);
    append(out, kCatApply);
    append(out, kCatLatticeStart);
    return out;
}

Bytes catTail() {
    Bytes out;
    append(out, kCatFeed);
    append(out, kCatSetPaper);
    append(out, kCatSetPaper);
    append(out, kCatSetPaper);
    append(out, kCatLatticeEnd);
    append(out, kCatGetState);
    return out;
}

void testPrinterIds() {
    CHECK(protocols::printerId(protocols::PrinterKind::FicheroD11s) == "demo-d11s");
    CHECK(protocols::printerId(protocols::PrinterKind::Cat) == "demo-cat");
    CHECK(protocols::printerId(protocols::PrinterKind::None).empty());
    CHECK(protocols::printerKindFromId("demo-d11s") == protocols::PrinterKind::FicheroD11s);
    CHECK(protocols::printerKindFromId("demo-cat") == protocols::PrinterKind::Cat);
    CHECK(protocols::printerKindFromId("other") == protocols::PrinterKind::None);
    CHECK(protocols::printerKindFromId("") == protocols::PrinterKind::None);
}

void testFicheroStream() {
    MonoBitmap empty;
    CHECK(protocols::buildFicheroJob({}, 2, 1, 0).empty());

    MonoBitmap page = blankPage(96, 2);
    page.set(0, 0);
    page.set(7, 0);
    page.set(95, 1);

    const Bytes expected = ficheroBlock(page, 1, 0);
    CHECK(equalBytes(protocols::buildFicheroJob({page}, 1, 1, 0), expected));
    CHECK(equalBytes(protocols::buildFicheroJob({page}, 1, -5, -5), ficheroBlock(page, 0, 0)));
    CHECK(equalBytes(protocols::buildFicheroJob({page}, 1, 9, 9), ficheroBlock(page, 2, 2)));

    Bytes two_copies = expected;
    append(two_copies, expected);
    CHECK(equalBytes(protocols::buildFicheroJob({page}, 2, 1, 0), two_copies));
    CHECK(equalBytes(protocols::buildFicheroJob({page}, 0, 1, 0), expected));

    CHECK(expected.size() == 33 + 24 + 6);
    CHECK(expected[0] == 0x10 && expected[1] == 0xFF && expected[2] == 0x10 && expected[3] == 0x00 &&
          expected[4] == 0x01);
    CHECK(expected[5] == 0x10 && expected[6] == 0xFF && expected[7] == 0x84 && expected[8] == 0x00);
    for (int i = 9; i < 21; ++i) {
        CHECK(expected[i] == 0x00);
    }
    CHECK(expected[21] == 0x10 && expected[22] == 0xFF && expected[23] == 0xFE && expected[24] == 0x01);
    CHECK(expected[25] == 0x1D && expected[26] == 0x76 && expected[27] == 0x30 && expected[28] == 0x00);
    CHECK(expected[29] == 0x0C && expected[30] == 0x00 && expected[31] == 0x02 && expected[32] == 0x00);
    CHECK(expected[33] == 0x81);
    for (int i = 34; i < 56; ++i) {
        CHECK(expected[i] == 0x00);
    }
    CHECK(expected[56] == 0x01);
    CHECK(expected[57] == 0x1D && expected[58] == 0x0C);
    CHECK(expected[59] == 0x10 && expected[60] == 0xFF && expected[61] == 0xFE && expected[62] == 0x45);

    MonoBitmap wide = blankPage(120, 1);
    wide.set(0, 0);
    wide.set(100, 0);
    MonoBitmap reference = blankPage(96, 1);
    reference.set(0, 0);
    CHECK(equalBytes(protocols::buildFicheroJob({wide}, 1, 1, 0), ficheroBlock(reference, 1, 0)));

    MonoBitmap zero_rows = blankPage(96, 0);
    const Bytes zero = protocols::buildFicheroJob({zero_rows}, 1, 1, 0);
    CHECK(zero.size() == 33 + 12 + 6);
    CHECK(equalBytes(zero, ficheroBlock(zero_rows, 1, 0)));

    const Bytes stop = protocols::stopCommand(protocols::PrinterKind::FicheroD11s);
    CHECK(equalBytes(stop, Bytes{0x10, 0xFF, 0xFE, 0x45}));
    CHECK(protocols::stopCommand(protocols::PrinterKind::None).empty());
}

void testCatStream() {
    CHECK(protocols::catEnergyForDensity(0) == 0x3000);
    CHECK(protocols::catEnergyForDensity(1) == 0x8000);
    CHECK(protocols::catEnergyForDensity(2) == 0xFFFF);
    CHECK(protocols::catEnergyForDensity(9) == 0x8000);
    CHECK(protocols::catEnergyForDensity(-4) == 0x8000);

    MonoBitmap white = blankPage(384, 1);
    Bytes white_expected = catHeader(kCatEnergyNormal);
    append(white_expected, kCatWhiteRow);
    append(white_expected, catTail());
    CHECK(equalBytes(protocols::buildCatJob({white}, 1, 1), white_expected));
    CHECK(white_expected.size() == 135);
    CHECK(equalBytes(protocols::buildCatJob({white}, 1, 0), [&]() {
              Bytes out = catHeader(kCatEnergyLight);
              append(out, kCatWhiteRow);
              append(out, catTail());
              return out;
          }()));
    CHECK(equalBytes(protocols::buildCatJob({white}, 1, 2), [&]() {
              Bytes out = catHeader(kCatEnergyDark);
              append(out, kCatWhiteRow);
              append(out, catTail());
              return out;
          }()));

    MonoBitmap black = blankPage(384, 1);
    for (int x = 0; x < 384; ++x) {
        black.set(x, 0);
    }
    Bytes black_expected = catHeader(kCatEnergyNormal);
    append(black_expected, kCatBlackRow);
    append(black_expected, catTail());
    CHECK(equalBytes(protocols::buildCatJob({black}, 1, 1), black_expected));

    MonoBitmap alt = blankPage(384, 1);
    for (int x = 0; x < 384; x += 2) {
        alt.set(x, 0);
    }
    Bytes alt_row = {0x51, 0x78, 0xA2, 0x00, 0x30, 0x00};
    for (int i = 0; i < 48; ++i) {
        alt_row.push_back(0x55);
    }
    alt_row.push_back(0xA5);
    alt_row.push_back(0xFF);
    Bytes alt_expected = catHeader(kCatEnergyNormal);
    append(alt_expected, alt_row);
    append(alt_expected, catTail());
    CHECK(equalBytes(protocols::buildCatJob({alt}, 1, 1), alt_expected));

    MonoBitmap two_rows = blankPage(384, 2);
    for (int x = 0; x < 384; ++x) {
        two_rows.set(x, 1);
    }
    Bytes two_expected = catHeader(kCatEnergyNormal);
    append(two_expected, kCatWhiteRow);
    append(two_expected, kCatBlackRow);
    append(two_expected, catTail());
    CHECK(equalBytes(protocols::buildCatJob({two_rows}, 1, 1), two_expected));

    Bytes copies_expected = white_expected;
    append(copies_expected, white_expected);
    CHECK(equalBytes(protocols::buildCatJob({white}, 2, 1), copies_expected));
    CHECK(equalBytes(protocols::buildCatJob({white}, 0, 1), white_expected));
    CHECK(protocols::buildCatJob({}, 1, 1).empty());

    const Bytes stop = protocols::stopCommand(protocols::PrinterKind::Cat);
    CHECK(equalBytes(stop, kCatLatticeEnd));
}

void testBuildJob() {
    MonoBitmap page = blankPage(96, 240);
    page.set(10, 20);
    const protocols::PrintJob fichero =
        protocols::buildJob(protocols::PrinterKind::FicheroD11s, {page}, 3, 1, 2);
    CHECK(fichero.kind == protocols::PrinterKind::FicheroD11s);
    CHECK(fichero.pages == 1);
    CHECK(fichero.copies == 3);
    CHECK(fichero.rows == 720);
    CHECK(equalBytes(fichero.data, protocols::buildFicheroJob({page}, 3, 1, 2)));

    MonoBitmap cat_page = blankPage(384, 10);
    const protocols::PrintJob cat = protocols::buildJob(protocols::PrinterKind::Cat, {cat_page, cat_page}, 2, 0, 1);
    CHECK(cat.kind == protocols::PrinterKind::Cat);
    CHECK(cat.pages == 2);
    CHECK(cat.copies == 2);
    CHECK(cat.rows == 40);
    CHECK(equalBytes(cat.data, protocols::buildCatJob({cat_page, cat_page}, 2, 0)));

    const protocols::PrintJob none = protocols::buildJob(protocols::PrinterKind::None, {page}, 0, 1, 0);
    CHECK(none.kind == protocols::PrinterKind::None);
    CHECK(none.data.empty());
    CHECK(none.pages == 1);
    CHECK(none.copies == 1);
    CHECK(none.rows == 240);
}

}  // namespace

int main() {
    testPrinterIds();
    testFicheroStream();
    testCatStream();
    testBuildJob();
    std::printf("test_protocols: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
