#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <set>
#include <utility>
#include <vector>

namespace custom_fields {

struct Point {
    float x;
    float y;
    float z;
};

class FieldCollisionIndex {
public:
    bool Build(std::vector<Point> samples);
    std::span<const Point> Candidates(const Point& point, float radius) const;
    bool HasCellWithin(const Point& point, float radius, float (*distance)(const Point*, const Point*)) const;

private:
    std::vector<Point> samples_;
    float Point::* axis_ = &Point::x;
};

std::optional<std::size_t> KeepRemovedFieldCells(std::span<Point> previous, std::span<Point> current);

struct FieldGrid {
    float minX;
    float maxX;
    float minZ;
    float maxZ;

    constexpr int Columns() const { return static_cast<int>((maxX - minX) / 10.0f); }
    constexpr int Rows() const { return static_cast<int>((maxZ - minZ) / 10.0f); }
};

struct FieldTemplate {
    const char* asset;
    float entranceX;
    FieldGrid grid;
};

inline constexpr FieldTemplate mediumField{
    "field_medium", 86.0f, {-78.33772f, 85.08827f, -50.68408f, 45.31802f}
};
inline constexpr FieldTemplate largeField{
    "field_big", 148.0f, {-139.62584f, 146.37714f, -89.26347f, 78.75295f}
};
constexpr std::size_t maxFieldCells = 16384;
constexpr std::size_t FieldMachineLimit(double hectares, double step = 5.0, std::size_t maximum = 65536)
{
    if (!(hectares > 0 && hectares < 65536) || step < 1 || maximum == 0) return 0;
    const auto count = 1 + static_cast<std::size_t>(hectares / step);
    return count < maximum ? count : maximum;
}
static_assert(mediumField.grid.Columns() * mediumField.grid.Rows() == 144);
static_assert(largeField.grid.Columns() * largeField.grid.Rows() == 448);

const FieldTemplate* FindFieldTemplate(const char* asset);
enum class FieldEdge { minX, maxX, minZ, maxZ };
FieldEdge EntranceEdge(const Point& outside, const Point& inside);
bool OnFieldSide(const FieldGrid& grid, FieldEdge edge, const Point& point, float margin);
bool ValidFieldGrid(const FieldGrid& grid);
bool IsExpandedGrid(const FieldGrid& grid, const FieldGrid& stock, FieldEdge edge);
FieldGrid ExpandGrid(FieldGrid stock, std::span<const Point> localPoints, FieldEdge edge = FieldEdge::maxX);
std::size_t GridCellCount(const FieldGrid& grid);
bool GridContainsCellCenter(const FieldGrid& grid, const Point& center);

struct CornerCut {
    Point origin;
    float localXFromWorldX;
    float localXFromWorldZ;
    float localZFromWorldX;
    float localZFromWorldZ;
    float cutX;
    float cutZ;
};

constexpr std::size_t detailPointsPerCell = 49;
constexpr std::size_t maxBoundaryPoints = 256;

using PaintedCells = std::set<std::pair<int, int>>;
// Select every cell between the endpoints, subject to the given size limits.
PaintedCells SelectRectangle(int ax, int az, int bx, int bz, std::size_t maxCells,
                             std::size_t maxWidth, std::size_t maxHeight);
// Trace a single, hole-free cell region. Coordinates are cell corners in grid units.
bool TracePaintedCells(const PaintedCells& cells, std::vector<std::pair<int, int>>& boundary);

enum class BoundaryResult {
    invalid,
    noEntrance,
    disconnected,
    valid
};

enum class BoundaryMode {
    placement,
    update
};

struct BoundaryClip {
    BoundaryResult result;
    std::size_t kept;
};

bool IsSimpleBoundary(std::span<const Point> vertices);
bool BoundaryContains(std::span<const Point> vertices, const Point& point);
bool BoundaryOverlaps(std::span<const Point> vertices, const FieldGrid& rectangle);
// A draft can check its estimated cells with an empty detail span.
BoundaryClip ClipBoundary(std::span<Point> cells, std::span<Point> detail,
                          std::span<const Point> vertices, const Point& entrance,
                          BoundaryMode mode = BoundaryMode::placement);

// Keep the samples and their detail groups in the game's original order.
std::size_t ClipCorner(std::span<Point> cells, std::span<Point> detail, const CornerCut& cut);
std::size_t ClipToGrid(std::span<Point> cells, std::span<Point> detail, const Point& origin,
                       float localXWorldX, float localXWorldZ, const FieldGrid& grid);

} // namespace custom_fields
