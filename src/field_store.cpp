#include "field_store.h"

#include <cmath>
#include <charconv>
#include <iomanip>
#include <istream>
#include <iterator>
#include <limits>
#include <locale>
#include <ostream>
#include <sstream>
#include <string>
#include <unordered_set>

namespace custom_fields {
namespace {

constexpr unsigned formatVersion = 2;
constexpr std::size_t maxRecords = 8192;

bool ValidRecord(const SavedBoundary& record)
{
    if (record.asset.empty() || record.asset.size() >= 256 ||
        record.asset.find_first_of("\r\n") != std::string::npos || record.asset.find('\0') != std::string::npos ||
        record.slot >= 262144 || !ValidFieldGrid(record.grid) ||
        !(std::abs(record.origin.x) < 40000 && std::abs(record.origin.y) < 10000 &&
          std::abs(record.origin.z) < 40000) ||
        !(std::abs(record.axisX * record.axisX + record.axisZ * record.axisZ - 1) < 0.01f) ||
        !IsSimpleBoundary(record.points)) {
        return false;
    }

    for (const auto& point : record.points) {
        if (!(std::abs(point.x) < 40000 && std::abs(point.y) < 10000 &&
              std::abs(point.z) < 40000)) {
            return false;
        }
    }
    return true;
}

bool WritePayload(std::ostream& out, const SnapshotKey& snapshot,
                  std::span<const SavedBoundary> boundaries)
{
    if (boundaries.size() > maxRecords) {
        return false;
    }
    out.imbue(std::locale::classic());
    out << "CUSTOM_FIELDS " << formatVersion << '\n';
    for (const auto value : snapshot) {
        out << static_cast<unsigned>(value) << ' ';
    }
    out << '\n' << boundaries.size() << '\n';
    out << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (const auto& entry : boundaries) {
        if (!ValidRecord(entry)) {
            return false;
        }
        out << entry.slot << ' ' << std::quoted(entry.asset) << ' '
            << entry.origin.x << ' ' << entry.origin.y << ' ' << entry.origin.z << ' '
            << entry.axisX << ' ' << entry.axisZ << ' '
            << entry.grid.minX << ' ' << entry.grid.maxX << ' ' << entry.grid.minZ << ' '
            << entry.grid.maxZ << ' ' << entry.points.size() << '\n';
        for (const auto& point : entry.points) {
            out << point.x << ' ' << point.y << ' ' << point.z << '\n';
        }
    }
    return static_cast<bool>(out);
}

bool ReadPayload(std::istream& in, const SnapshotKey& snapshot,
                 std::vector<SavedBoundary>& boundaries)
{
    in.imbue(std::locale::classic());
    std::string magic;
    unsigned version = 0;
    if (!(in >> magic >> version) || magic != "CUSTOM_FIELDS" || (version != 1 && version != formatVersion)) {
        return false;
    }
    for (const auto expected : snapshot) {
        unsigned value = 0;
        if (!(in >> value) || value != expected) {
            return false;
        }
    }
    std::size_t count = 0;
    if (!(in >> count) || count > maxRecords) {
        return false;
    }
    std::vector<SavedBoundary> parsed;
    std::unordered_set<std::uint32_t> slots;
    parsed.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        SavedBoundary entry{};
        std::size_t points = 0;
        if (!(in >> entry.slot >> std::quoted(entry.asset) >> entry.origin.x >> entry.origin.y >> entry.origin.z
              >> entry.axisX >> entry.axisZ >> entry.grid.minX >> entry.grid.maxX
              >> entry.grid.minZ >> entry.grid.maxZ >> points) ||
            points < 3 || points > maxBoundaryPoints || !slots.insert(entry.slot).second) {
            return false;
        }
        if (version == 1) {
            const auto* stock = FindFieldTemplate(entry.asset.c_str());
            if (!stock || !IsExpandedGrid(entry.grid, stock->grid, FieldEdge::maxX) ||
                (stock == &mediumField && GridCellCount(entry.grid) != GridCellCount(stock->grid))) {
                return false;
            }
        }
        entry.points.resize(points);
        for (auto& point : entry.points) {
            if (!(in >> point.x >> point.y >> point.z)) {
                return false;
            }
        }
        if (!ValidRecord(entry)) {
            return false;
        }
        parsed.push_back(std::move(entry));
    }
    if ((in >> std::ws).peek() != std::char_traits<char>::eof()) {
        return false;
    }
    boundaries = std::move(parsed);
    return true;
}

std::uint64_t PayloadChecksum(std::string_view contents)
{
    std::uint64_t value = 14695981039346656037ull;
    for (const unsigned char byte : contents) {
        value = (value ^ byte) * 1099511628211ull;
    }
    return value;
}

} // namespace

bool WriteBoundaries(std::ostream& out, const SnapshotKey& snapshot,
                     std::span<const SavedBoundary> boundaries)
{
    std::ostringstream payload;
    if (!WritePayload(payload, snapshot, boundaries)) {
        return false;
    }
    const auto contents = std::move(payload).str();
    out.imbue(std::locale::classic());
    out << contents << PayloadChecksum(contents) << '\n';
    return static_cast<bool>(out);
}

bool ReadBoundaries(std::istream& in, const SnapshotKey& snapshot,
                    std::vector<SavedBoundary>& boundaries)
{
    const std::string contents{std::istreambuf_iterator<char>(in), {}};
    if (contents.size() < 3 || contents.back() != '\n') {
        return false;
    }
    const auto separator = contents.rfind('\n', contents.size() - 2);
    if (separator == std::string::npos) {
        return false;
    }
    const std::string_view payload(contents.data(), separator + 1);
    const auto last = contents.data() + contents.size() - 1;
    std::uint64_t savedChecksum = 0;
    const auto checksum = std::from_chars(contents.data() + separator + 1, last, savedChecksum);
    if (checksum.ec != std::errc{} || checksum.ptr != last || savedChecksum != PayloadChecksum(payload)) {
        return false;
    }
    std::istringstream text{std::string(payload)};
    return ReadPayload(text, snapshot, boundaries);
}

} // namespace custom_fields
