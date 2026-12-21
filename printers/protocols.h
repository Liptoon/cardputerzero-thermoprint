#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/bitmap.h"

namespace protocols {

using Bytes = std::vector<uint8_t>;

enum class PrinterKind { None, FicheroD11s, Cat };

struct PrintJob {
    PrinterKind kind = PrinterKind::None;
    Bytes data;
    int pages = 0;
    int rows = 0;
    int copies = 1;
};

Bytes buildFicheroJob(const std::vector<MonoBitmap>& pages, int copies, int density, int paper_type);
Bytes buildCatJob(const std::vector<MonoBitmap>& pages, int copies, int density);
PrintJob buildJob(PrinterKind kind, const std::vector<MonoBitmap>& pages, int copies, int density, int paper_type);
Bytes stopCommand(PrinterKind kind);
uint16_t catEnergyForDensity(int density);
std::string printerId(PrinterKind kind);
PrinterKind printerKindFromId(const std::string& id);

}  // namespace protocols
