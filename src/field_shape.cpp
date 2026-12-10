#include "field_shape.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <new>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

namespace custom_fields {

PaintedCells SelectRectangle(int ax, int az, int bx, int bz, std::size_t maxCells,
                             std::size_t maxWidth, std::size_t maxHeight)
{
    const auto minX = std::min<std::int64_t>(ax, bx), maxX = std::max<std::int64_t>(ax, bx);
    const auto minZ = std::min<std::int64_t>(az, bz), maxZ = std::max<std::int64_t>(az, bz);
    const auto width = static_cast<std::uint64_t>(maxX - minX + 1);
    const auto height = static_cast<std::uint64_t>(maxZ - minZ + 1);
    if (width > maxWidth || height > maxHeight || width > maxCells || height > maxCells / width)
        return {};
    PaintedCells result;
    for (auto x = minX; x <= maxX; ++x)
        for (auto z = minZ; z <= maxZ; ++z)
            result.emplace(static_cast<int>(x), static_cast<int>(z));
    return result;
}

bool TracePaintedCells(const PaintedCells& cells, std::vector<std::pair<int, int>>& boundary)
{
    boundary.clear();
    if (cells.empty()) return false;
    using Vertex = std::pair<int, int>;
    std::map<Vertex, Vertex> edges;
    const auto add = [&](Vertex a, Vertex b) { return edges.emplace(a, b).second; };
    for (const auto& [x, z] : cells) {
        if ((!cells.contains({x, z - 1}) && !add({x, z}, {x + 1, z})) ||
            (!cells.contains({x + 1, z}) && !add({x + 1, z}, {x + 1, z + 1})) ||
            (!cells.contains({x, z + 1}) && !add({x + 1, z + 1}, {x, z + 1})) ||
            (!cells.contains({x - 1, z}) && !add({x, z + 1}, {x, z}))) return false;
    }
    const auto start = edges.begin()->first;
    auto current = start;
    std::vector<Vertex> path;
    do {
        const auto it = edges.find(current);
        if (it == edges.end()) return false;
        path.push_back(current);
        current = it->second;
        edges.erase(it);
    } while (current != start);
    if (!edges.empty() || path.size() < 4) return false;
    for (std::size_t i = 0; i < path.size(); ++i) {
        const auto& a = path[(i + path.size() - 1) % path.size()];
        const auto& b = path[i];
        const auto& c = path[(i + 1) % path.size()];
        if ((b.first - a.first) * (c.second - b.second) !=
            (b.second - a.second) * (c.first - b.first)) boundary.push_back(b);
    }
    return boundary.size() >= 4 && boundary.size() <= maxBoundaryPoints;
}

namespace {

bool Finite(const Point& point)
{
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

double DistanceSquared(const Point& first, const Point& second)
{
    const double dx = static_cast<double>(first.x) - second.x;
    const double dz = static_cast<double>(first.z) - second.z;
    return dx * dx + dz * dz;
}

double Cross(const Point& first, const Point& second, const Point& point)
{
    return (static_cast<double>(second.x) - first.x) * (static_cast<double>(point.z) - first.z) -
        (static_cast<double>(second.z) - first.z) * (static_cast<double>(point.x) - first.x);
}

bool OnEdge(const Point& a, const Point& b, const Point& point, double cross)
{
    return std::abs(cross) < 0.0001 &&
        point.x >= std::min(a.x, b.x) && point.x <= std::max(a.x, b.x) &&
        point.z >= std::min(a.z, b.z) && point.z <= std::max(a.z, b.z);
}

bool EdgesCross(const Point& a, const Point& b, const Point& c, const Point& d)
{
    const auto abc = Cross(a, b, c);
    const auto abd = Cross(a, b, d);
    const auto cda = Cross(c, d, a);
    const auto cdb = Cross(c, d, b);
    const auto opposite = [](double left, double right) {
        return (left < 0 && right > 0) || (left > 0 && right < 0);
    };
    return (opposite(abc, abd) && opposite(cda, cdb)) || OnEdge(a, b, c, abc) ||
        OnEdge(a, b, d, abd) || OnEdge(c, d, a, cda) || OnEdge(c, d, b, cdb);
}

bool Inside(std::span<const Point> vertices, const Point& point)
{
    bool inside = false;
    for (std::size_t i = 0, j = vertices.size() - 1; i < vertices.size(); j = i++) {
        const auto& a = vertices[j];
        const auto& b = vertices[i];
        const auto cross = Cross(a, b, point);
        if (OnEdge(a, b, point, cross)) {
            return true;
        }
        if ((a.z > point.z) != (b.z > point.z) && ((cross > 0) == (b.z > a.z))) {
            inside = !inside;
        }
    }
    return inside;
}

void MoveCell(std::span<Point> cells, std::span<Point> detail, std::size_t index, std::size_t kept)
{
    if (kept != index) {
        cells[kept] = cells[index];
        if (!detail.empty()) {
            std::copy_n(detail.data() + index * detailPointsPerCell, detailPointsPerCell,
                        detail.data() + kept * detailPointsPerCell);
        }
    }
}

} // namespace

static double CollisionSearchExtent(float radius)
{
    // Include a margin for rounding in the game's float distance calculation.
    return static_cast<double>(radius) * 1.00001 + 0.00001;
}

bool FieldCollisionIndex::Build(std::vector<Point> samples)
{
    samples_.clear();
    if (samples.empty() || !std::ranges::all_of(samples, Finite)) {
        return false;
    }

    const auto byX = std::ranges::minmax_element(samples, {}, &Point::x);
    const auto byZ = std::ranges::minmax_element(samples, {}, &Point::z);
    axis_ = byZ.max->z - byZ.min->z > byX.max->x - byX.min->x ? &Point::z : &Point::x;
    std::ranges::sort(samples, {}, axis_);
    samples_ = std::move(samples);
    return true;
}

std::span<const Point> FieldCollisionIndex::Candidates(const Point& point, float radius) const
{
    const double extent = CollisionSearchExtent(radius);
    const double coordinate = point.*axis_;
    const auto first = std::ranges::lower_bound(samples_, coordinate - extent, {}, axis_);
    const auto last = std::ranges::upper_bound(first, samples_.end(), coordinate + extent, {}, axis_);
    return {first, last};
}

bool FieldCollisionIndex::HasCellWithin(const Point& point, float radius,
                                       float (*distance)(const Point*, const Point*)) const
{
    const auto otherAxis = axis_ == &Point::x ? &Point::z : &Point::x;
    const auto extent = CollisionSearchExtent(radius);
    return std::ranges::any_of(Candidates(point, radius), [&](const Point& cell) {
        return std::abs(static_cast<double>(point.*otherAxis) - cell.*otherAxis) <= extent &&
            distance(&point, &cell) < radius;
    });
}

std::optional<std::size_t> KeepRemovedFieldCells(std::span<Point> previous, std::span<Point> current)
{
    if (!std::ranges::all_of(previous, Finite) || !std::ranges::all_of(current, Finite)) {
        return std::nullopt;
    }

    const auto equal = [](const Point& a, const Point& b) {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    };
    if (std::ranges::equal(previous, current, equal)) {
        return 0;
    }

    const auto less = [](const Point& a, const Point& b) {
        if (a.x != b.x) {
            return a.x < b.x;
        }
        if (a.y != b.y) {
            return a.y < b.y;
        }
        return a.z < b.z;
    };
    std::ranges::sort(current, less);
    const auto tail = std::ranges::remove_if(previous, [&](const Point& cell) {
        return std::ranges::binary_search(current, cell, less);
    });
    return static_cast<std::size_t>(tail.begin() - previous.begin());
}

bool BoundaryOverlaps(std::span<const Point> vertices, const FieldGrid& rectangle)
{
    if (vertices.empty()) {
        return false;
    }
    const Point corners[]{{rectangle.minX, 0, rectangle.minZ}, {rectangle.maxX, 0, rectangle.minZ},
                          {rectangle.maxX, 0, rectangle.maxZ}, {rectangle.minX, 0, rectangle.maxZ}};
    if (Inside(vertices, corners[0])) {
        return true;
    }
    for (std::size_t i = 0, previous = vertices.size() - 1; i < vertices.size(); previous = i++) {
        const auto& point = vertices[i];
        if (point.x >= rectangle.minX && point.x <= rectangle.maxX &&
            point.z >= rectangle.minZ && point.z <= rectangle.maxZ) {
            return true;
        }
        for (std::size_t j = 0; j < std::size(corners); ++j) {
            if (EdgesCross(vertices[previous], point, corners[j], corners[(j + 1) % std::size(corners)])) {
                return true;
            }
        }
    }
    return false;
}

bool BoundaryContains(std::span<const Point> vertices, const Point& point)
{
    return Inside(vertices, point);
}

const FieldTemplate* FindFieldTemplate(const char* asset)
{
    if (asset && std::strcmp(asset, mediumField.asset) == 0) {
        return &mediumField;
    }
    if (asset && std::strcmp(asset, largeField.asset) == 0) {
        return &largeField;
    }
    return nullptr;
}

FieldEdge EntranceEdge(const Point& outside, const Point& inside)
{
    const auto x = outside.x - inside.x;
    const auto z = outside.z - inside.z;
    if (std::abs(x) >= std::abs(z)) {
        return x < 0 ? FieldEdge::minX : FieldEdge::maxX;
    }
    return z < 0 ? FieldEdge::minZ : FieldEdge::maxZ;
}

bool OnFieldSide(const FieldGrid& grid, FieldEdge edge, const Point& point, float margin)
{
    switch (edge) {
    case FieldEdge::minX: return point.x >= grid.minX - margin;
    case FieldEdge::maxX: return point.x <= grid.maxX + margin;
    case FieldEdge::minZ: return point.z >= grid.minZ - margin;
    case FieldEdge::maxZ: return point.z <= grid.maxZ + margin;
    }
    return false;
}

bool ValidFieldGrid(const FieldGrid& grid)
{
    return std::abs(grid.minX) < 80000 && std::abs(grid.maxX) < 80000 &&
        std::abs(grid.minZ) < 80000 && std::abs(grid.maxZ) < 80000 &&
        GridCellCount(grid) > 0 && GridCellCount(grid) <= maxFieldCells;
}

bool IsExpandedGrid(const FieldGrid& grid, const FieldGrid& stock, FieldEdge edge)
{
    const auto validOffset = [](float offset, bool fixed) {
        return offset >= -0.01f && std::abs(std::remainder(offset, 10.0f)) < 0.02f &&
            (!fixed || std::abs(offset) < 0.02f);
    };
    return ValidFieldGrid(grid) &&
        validOffset(stock.minX - grid.minX, edge == FieldEdge::minX) &&
        validOffset(grid.maxX - stock.maxX, edge == FieldEdge::maxX) &&
        validOffset(stock.minZ - grid.minZ, edge == FieldEdge::minZ) &&
        validOffset(grid.maxZ - stock.maxZ, edge == FieldEdge::maxZ);
}

FieldGrid ExpandGrid(FieldGrid stock, std::span<const Point> localPoints, FieldEdge edge)
{
    FieldGrid expanded = stock;
    for (const auto& point : localPoints) {
        if (edge != FieldEdge::minX) {
            expanded.minX = std::min(expanded.minX, stock.minX -
                10.0f * std::ceil((stock.minX - point.x) / 10.0f));
        }
        if (edge != FieldEdge::maxX) {
            expanded.maxX = std::max(expanded.maxX, stock.maxX +
                10.0f * std::ceil((point.x - stock.maxX) / 10.0f));
        }
        if (edge != FieldEdge::minZ) {
            expanded.minZ = std::min(expanded.minZ, stock.minZ -
                10.0f * std::ceil((stock.minZ - point.z) / 10.0f));
        }
        if (edge != FieldEdge::maxZ) {
            expanded.maxZ = std::max(expanded.maxZ, stock.maxZ +
                10.0f * std::ceil((point.z - stock.maxZ) / 10.0f));
        }
    }
    return expanded;
}

std::size_t GridCellCount(const FieldGrid& grid)
{
    const auto columns = grid.Columns();
    const auto rows = grid.Rows();
    if (columns <= 0 || rows <= 0) {
        return 0;
    }
    return static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows);
}

bool GridContainsCellCenter(const FieldGrid& grid, const Point& center)
{
    if (grid.Columns() <= 0 || grid.Rows() <= 0) return false;
    const auto firstX = (grid.minX + grid.maxX) * 0.5f + (grid.Columns() - 1) * 5.0f;
    const auto firstZ = (grid.minZ + grid.maxZ) * 0.5f + (grid.Rows() - 1) * 5.0f;
    const auto col = (firstX - center.x) / 10.0f;
    const auto row = (firstZ - center.z) / 10.0f;
    return std::isfinite(col) && std::isfinite(row) && col >= -0.001f && row >= -0.001f &&
        col <= grid.Columns() - 1 + 0.001f && row <= grid.Rows() - 1 + 0.001f &&
        std::abs(col - std::round(col)) < 0.001f && std::abs(row - std::round(row)) < 0.001f;
}

bool IsSimpleBoundary(std::span<const Point> vertices)
{
    if (vertices.size() < 3 || vertices.size() > maxBoundaryPoints ||
        !std::ranges::all_of(vertices, Finite)) {
        return false;
    }
    double twiceArea = 0;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        const auto next = (i + 1) % vertices.size();
        if (DistanceSquared(vertices[i], vertices[next]) < 0.25) {
            return false;
        }
        twiceArea += Cross(vertices.front(), vertices[i], vertices[next]);
        for (std::size_t j = i + 2; j < vertices.size(); ++j) {
            const auto otherNext = (j + 1) % vertices.size();
            if (otherNext != i && EdgesCross(vertices[i], vertices[next], vertices[j], vertices[otherNext])) {
                return false;
            }
        }
    }
    return std::abs(twiceArea) >= 200;
}

BoundaryClip ClipBoundary(std::span<Point> cells, std::span<Point> detail,
                          std::span<const Point> vertices, const Point& entrance, BoundaryMode mode)
{
    const BoundaryClip invalid{BoundaryResult::invalid, cells.size()};
    if (cells.size() > maxFieldCells || (!detail.empty() && detail.size() != cells.size() * detailPointsPerCell) ||
        !Finite(entrance) || !IsSimpleBoundary(vertices) || !std::ranges::all_of(cells, Finite)) {
        return invalid;
    }

    const auto indexKey = [](int x, int z) {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) |
            static_cast<std::uint32_t>(z);
    };
    const auto bucket = [](float coord) { return static_cast<int>(std::floor(coord / 10.5f)); };
    std::vector<unsigned char> flags;
    std::vector<std::size_t> queue;
    std::unordered_multimap<std::uint64_t, std::size_t> buckets;
    try {
        flags.resize(cells.size());
        queue.reserve(cells.size());
        buckets.reserve(cells.size());
    } catch (const std::bad_alloc&) {
        return invalid;
    }
    std::size_t count = 0;
    std::size_t entranceCell = cells.size();
    double nearestEntrance = 22.0 * 22.0;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (!Inside(vertices, cells[i])) {
            continue;
        }
        if (std::abs(cells[i].x) > 100000 || std::abs(cells[i].z) > 100000) {
            return invalid;
        }
        try {
            buckets.emplace(indexKey(bucket(cells[i].x), bucket(cells[i].z)), i);
        } catch (const std::bad_alloc&) {
            return invalid;
        }
        flags[i] = 1;
        ++count;
        const auto distance = DistanceSquared(cells[i], entrance);
        if (distance <= nearestEntrance) {
            nearestEntrance = distance;
            entranceCell = i;
        }
    }
    const bool updating = mode == BoundaryMode::update;
    if (count < (updating ? 1u : 4u)) {
        return invalid;
    }
    if (entranceCell == cells.size()) {
        if (!updating) {
            return {BoundaryResult::noEntrance, cells.size()};
        }
    } else {
        queue.push_back(entranceCell);
        flags[entranceCell] = 2;
        for (std::size_t head = 0; head < queue.size(); ++head) {
            const auto& cell = cells[queue[head]];
            const auto x = bucket(cell.x);
            const auto z = bucket(cell.z);
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dz = -1; dz <= 1; ++dz) {
                    const auto [begin, end] = buckets.equal_range(indexKey(x + dx, z + dz));
                    for (auto item = begin; item != end; ++item) {
                        const auto i = item->second;
                        if (flags[i] == 1 && DistanceSquared(cell, cells[i]) <= 110.25) {
                            flags[i] = 2;
                            queue.push_back(i);
                        }
                    }
                }
            }
        }
        if (queue.size() != count && !updating) {
            return {BoundaryResult::disconnected, cells.size()};
        }
    }

    std::size_t kept = 0;
    for (std::size_t index = 0; index < cells.size(); ++index) {
        if (flags[index] == (entranceCell == cells.size() ? 1 : 2)) {
            MoveCell(cells, detail, index, kept++);
        }
    }
    return {BoundaryResult::valid, kept};
}

std::size_t ClipCorner(std::span<Point> cells, std::span<Point> detail, const CornerCut& cut)
{
    if (detail.size() % detailPointsPerCell != 0 ||
        detail.size() / detailPointsPerCell != cells.size()) {
        return cells.size();
    }

    const auto outside = [&cut](const Point& point) {
        const auto dx = point.x - cut.origin.x;
        const auto dz = point.z - cut.origin.z;
        const auto localX = dx * cut.localXFromWorldX + dz * cut.localXFromWorldZ;
        const auto localZ = dx * cut.localZFromWorldX + dz * cut.localZFromWorldZ;
        return localX < cut.cutX && localZ > cut.cutZ;
    };

    for (const auto& cell : cells) {
        if (!std::isfinite(cell.x) || !std::isfinite(cell.y) || !std::isfinite(cell.z)) {
            return cells.size();
        }
    }

    const auto discarded = std::ranges::count_if(cells, outside);
    if (discarded == 0 || static_cast<std::size_t>(discarded) == cells.size()) {
        return cells.size();
    }

    std::size_t kept = 0;
    for (std::size_t index = 0; index < cells.size(); ++index) {
        if (outside(cells[index])) {
            continue;
        }
        MoveCell(cells, detail, index, kept);
        ++kept;
    }
    return kept;
}

std::size_t ClipToGrid(std::span<Point> cells, std::span<Point> detail, const Point& origin,
                       float localXWorldX, float localXWorldZ, const FieldGrid& grid)
{
    if (detail.size() != cells.size() * detailPointsPerCell) {
        return cells.size();
    }

    std::size_t kept = 0;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const auto dx = cells[i].x - origin.x;
        const auto dz = cells[i].z - origin.z;
        const auto x = dx * localXWorldX + dz * localXWorldZ;
        const auto z = dz * localXWorldX - dx * localXWorldZ;
        if (x >= grid.minX && x <= grid.maxX && z >= grid.minZ && z <= grid.maxZ) {
            MoveCell(cells, detail, i, kept++);
        }
    }
    return kept;
}

} // namespace custom_fields
