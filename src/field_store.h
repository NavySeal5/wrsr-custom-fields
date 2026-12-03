#pragma once

#include "field_shape.h"

#include <array>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace custom_fields {

using SnapshotKey = std::array<unsigned char, 64>;

struct SavedBoundary {
    std::uint32_t slot;
    std::string asset;
    Point origin;
    float axisX;
    float axisZ;
    FieldGrid grid;
    std::vector<Point> points;
};

bool WriteBoundaries(std::ostream& out, const SnapshotKey& snapshot,
                     std::span<const SavedBoundary> boundaries);
bool ReadBoundaries(std::istream& in, const SnapshotKey& snapshot,
                    std::vector<SavedBoundary>& boundaries);

} // namespace custom_fields
