#include "printers/protocols.h"

#include <algorithm>

namespace protocols {

namespace {

const uint8_t kCatChecksumTable[256] = {
    0,   7,  14,   9,  28,  27,  18,  21,  56,  63,  54,  49,  36,  35,  42,  45,
    112, 119, 126, 121, 108, 107,  98, 101,  72,  79,  70,  65,  84,  83,  90,  93,
    224, 231, 238, 233, 252, 251, 242, 245, 216, 223, 214, 209, 196, 195, 202, 205,
    144, 151, 158, 153, 140, 139, 130, 133, 168, 175, 166, 161, 180, 179, 186, 189,
    199, 192, 201, 206, 219, 220, 213, 210, 255, 248, 241, 246, 227, 228, 237, 234,
    183, 176, 185, 190, 171, 172, 165, 162, 143, 136, 129, 134, 147, 148, 157, 154,
     39,  32,  41,  46,  59,  60,  53,  50,  31,  24,  17,  22,   3,   4,  13,  10,
     87,  80,  89,  94,  75,  76,  69,  66, 111, 104,  97, 102, 115, 116, 125, 122,
    137, 142, 135, 128, 149, 146, 155, 156, 177, 182, 191, 184, 173, 170, 163, 164,
    249, 254, 247, 240, 229, 226, 235, 236, 193, 198, 207, 200, 221, 218, 211, 212,
    105, 110, 103,  96, 117, 114, 123, 124,  81,  86,  95,  88,  77,  74,  67,  68,
     25,  30,  23,  16,   5,   2,  11,  12,  33,  38,  47,  40,  61,  58,  51,  52,
     78,  73,  64,  71,  82,  85,  92,  91, 118, 113, 120, 127, 106, 109, 100,  99,
     62,  57,  48,  55,  34,  37,  44,  43,   6,   1,   8,  15,  26,  29,  20,  19,
    174, 169, 160, 167, 178, 181, 188, 187, 150, 145, 152, 159, 138, 141, 132, 131,
    222, 217, 208, 215, 194, 197, 204, 203, 230, 225, 232, 239, 250, 253, 244, 243,
};

void append(Bytes& out, const Bytes& data) { out.insert(out.end(), data.begin(), data.end()); }

uint8_t catChecksum(const Bytes& data, size_t offset, size_t length) {
    uint8_t crc = 0;
    for (size_t i = offset; i < offset + length; ++i) {
        crc = kCatChecksumTable[(crc ^ data[i]) & 0xFF];
    }
    return crc;
}

Bytes catBuildCmd(uint8_t command, const Bytes& payload) {
    Bytes out = {0x51, 0x78, command, 0x00, static_cast<uint8_t>(payload.size() & 0xFF), 0x00};
    append(out, payload);
    out.push_back(catChecksum(out, 6, payload.size()));
    out.push_back(0xFF);
    return out;
}

Bytes catSimpleCmd(uint8_t command, const Bytes& payload) {
    Bytes out = {0x51, 0x78, command, 0x00, static_cast<uint8_t>(payload.size()), 0x00};
    append(out, payload);
    out.push_back(catChecksum(out, 6, payload.size()));
    out.push_back(0xFF);
    return out;
}

Bytes encodeRun(int count, int value) {
    Bytes out;
    while (count > 0x7F) {
        out.push_back(static_cast<uint8_t>(0x7F | (value << 7)));
        count -= 0x7F;
    }
    if (count > 0) {
        out.push_back(static_cast<uint8_t>((value << 7) | count));
    }
    return out;
}

Bytes catRowCommand(const MonoBitmap& page, int y) {
    Bytes run_length;
    int count = 0;
    int last = -1;
    for (int x = 0; x < 384; ++x) {
        const int value = page.get(x, y) ? 1 : 0;
        if (value == last) {
            ++count;
        } else {
            if (last >= 0) {
                append(run_length, encodeRun(count, last));
            }
            count = 1;
            last = value;
        }
    }
    if (count > 0 && last >= 0) {
        append(run_length, encodeRun(count, last));
    }
    if (run_length.size() <= 48) {
        Bytes out = {0x51, 0x78, 0xBF, 0x00, static_cast<uint8_t>(run_length.size() & 0xFF), 0x00};
        append(out, run_length);
        out.push_back(catChecksum(out, 6, run_length.size()));
        out.push_back(0xFF);
        return out;
    }
    Bytes raw;
    for (int chunk = 0; chunk < 384; chunk += 8) {
        uint8_t byte = 0;
        for (int bit = 0; bit < 8; ++bit) {
            if (page.get(chunk + bit, y)) {
                byte |= static_cast<uint8_t>(1U << bit);
            }
        }
        raw.push_back(byte);
    }
    Bytes out = {0x51, 0x78, 0xA2, 0x00, static_cast<uint8_t>(raw.size() & 0xFF), 0x00};
    append(out, raw);
    out.push_back(catChecksum(out, 6, raw.size()));
    out.push_back(0xFF);
    return out;
}

Bytes catGetDevState() { return catBuildCmd(0xA3, {0x00}); }
Bytes catSetQuality200Dpi() { return catBuildCmd(0xA4, {0x32}); }
Bytes catSetEnergy(uint16_t value) {
    return catSimpleCmd(0xAF, {static_cast<uint8_t>((value >> 8) & 0xFF), static_cast<uint8_t>(value & 0xFF)});
}
Bytes catApplyEnergy() { return catSimpleCmd(0xBE, {0x01}); }
Bytes catLatticeStart() {
    return catBuildCmd(0xA6, {0xAA, 0x55, 0x17, 0x38, 0x44, 0x5F, 0x5F, 0x5F, 0x44, 0x38, 0x2C});
}
Bytes catLatticeEnd() {
    return catBuildCmd(0xA6, {0xAA, 0x55, 0x17, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x17});
}
Bytes catSetPaper() { return catBuildCmd(0xA1, {0x30, 0x00}); }
Bytes catFeedPaper(uint8_t amount) { return catSimpleCmd(0xBD, {amount}); }

Bytes ficheroRasterHeader(int width_bytes, int height_rows) {
    return {
        0x1D, 0x76, 0x30, 0x00,
        static_cast<uint8_t>(width_bytes & 0xFF), static_cast<uint8_t>((width_bytes >> 8) & 0xFF),
        static_cast<uint8_t>(height_rows & 0xFF), static_cast<uint8_t>((height_rows >> 8) & 0xFF),
    };
}

void appendCatPage(Bytes& out, const MonoBitmap& page, uint16_t energy) {
    append(out, catGetDevState());
    append(out, catSetQuality200Dpi());
    append(out, catSetEnergy(energy));
    append(out, catApplyEnergy());
    append(out, catLatticeStart());
    for (int y = 0; y < page.height; ++y) {
        append(out, catRowCommand(page, y));
    }
    append(out, catFeedPaper(25));
    append(out, catSetPaper());
    append(out, catSetPaper());
    append(out, catSetPaper());
    append(out, catLatticeEnd());
    append(out, catGetDevState());
}

}  // namespace

uint16_t catEnergyForDensity(int density) {
    switch (density) {
        case 0:
            return 0x3000;
        case 2:
            return 0xFFFF;
        default:
            return 0x8000;
    }
}

Bytes buildFicheroJob(const std::vector<MonoBitmap>& pages, int copies, int density, int paper_type) {
    Bytes out;
    const int level = std::max(0, std::min(2, density));
    const int paper = std::max(0, std::min(2, paper_type));
    for (int copy = 0; copy < std::max(1, copies); ++copy) {
        for (const MonoBitmap& page : pages) {
            append(out, {0x10, 0xFF, 0x10, 0x00, static_cast<uint8_t>(level)});
            append(out, {0x10, 0xFF, 0x84, static_cast<uint8_t>(paper)});
            append(out, Bytes(12, 0x00));
            append(out, {0x10, 0xFF, 0xFE, 0x01});
            const int width_bytes = 12;
            const int height = std::max(1, std::min(page.height, 65535));
            append(out, ficheroRasterHeader(width_bytes, height));
            const size_t row_start = out.size();
            out.resize(row_start + static_cast<size_t>(width_bytes) * height, 0);
            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < 96; ++x) {
                    if (page.get(x, y)) {
                        out[row_start + static_cast<size_t>(y) * width_bytes + x / 8] |= static_cast<uint8_t>(0x80 >> (x % 8));
                    }
                }
            }
            append(out, {0x1D, 0x0C});
            append(out, {0x10, 0xFF, 0xFE, 0x45});
        }
    }
    return out;
}

Bytes buildCatJob(const std::vector<MonoBitmap>& pages, int copies, int density) {
    Bytes out;
    const uint16_t energy = catEnergyForDensity(density);
    for (int copy = 0; copy < std::max(1, copies); ++copy) {
        for (const MonoBitmap& page : pages) {
            appendCatPage(out, page, energy);
        }
    }
    return out;
}

PrintJob buildJob(PrinterKind kind, const std::vector<MonoBitmap>& pages, int copies, int density, int paper_type) {
    PrintJob job;
    job.kind = kind;
    job.pages = static_cast<int>(pages.size());
    job.copies = std::max(1, copies);
    job.rows = 0;
    for (const MonoBitmap& page : pages) {
        job.rows += page.height * job.copies;
    }
    if (kind == PrinterKind::FicheroD11s) {
        job.data = buildFicheroJob(pages, copies, density, paper_type);
    } else if (kind == PrinterKind::Cat) {
        job.data = buildCatJob(pages, copies, density);
    }
    return job;
}

Bytes stopCommand(PrinterKind kind) {
    if (kind == PrinterKind::FicheroD11s) {
        return {0x10, 0xFF, 0xFE, 0x45};
    }
    if (kind == PrinterKind::Cat) {
        return catLatticeEnd();
    }
    return {};
}

std::string printerId(PrinterKind kind) {
    switch (kind) {
        case PrinterKind::FicheroD11s:
            return "demo-d11s";
        case PrinterKind::Cat:
            return "demo-cat";
        default:
            return "";
    }
}

PrinterKind printerKindFromId(const std::string& id) {
    if (id == "demo-d11s") {
        return PrinterKind::FicheroD11s;
    }
    if (id == "demo-cat") {
        return PrinterKind::Cat;
    }
    return PrinterKind::None;
}

}  // namespace protocols
