#include "../src/field_shape.h"
#include "../src/field_store.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <climits>
#include <cmath>
#include <sstream>
#include <vector>

void TestPaintedCells()
{
    using namespace custom_fields;
    PaintedCells cells{{0, 0}, {1, 0}, {0, 1}};
    std::vector<std::pair<int, int>> outline;
    assert(TracePaintedCells(cells, outline));
    assert(outline.size() == 6);
    std::vector<Point> boundary;
    for (const auto& [x, z] : outline) boundary.push_back({10.0f * x - 5, 0, 10.0f * z - 5});
    assert(IsSimpleBoundary(boundary));
    assert(BoundaryContains(boundary, {0, 0, 0}));
    assert(BoundaryContains(boundary, {10, 0, 0}));
    assert(!BoundaryContains(boundary, {10, 0, 10}));
    cells.insert({1, 1});
    assert(TracePaintedCells(cells, outline) && outline.size() == 4);
    cells = {{0, 0}, {1, 1}};
    assert(!TracePaintedCells(cells, outline));
    cells = {{0, 0}, {2, 0}};
    assert(!TracePaintedCells(cells, outline));
    cells.clear();
    for (int x = 0; x < 3; ++x) for (int z = 0; z < 3; ++z)
        if (x != 1 || z != 1) cells.emplace(x, z);
    assert(!TracePaintedCells(cells, outline));
    cells.clear();
    assert(!TracePaintedCells(cells, outline));
    for (int x = 0; x < 130; ++x) {
        cells.emplace(x, 0);
        if (x % 2 == 0) cells.emplace(x, 1);
    }
    assert(!TracePaintedCells(cells, outline));

    const auto stock = mediumField.grid;
    const Point first{(stock.minX + stock.maxX) * 0.5f + (stock.Columns() - 1) * 5.0f,
                      0, (stock.minZ + stock.maxZ) * 0.5f + (stock.Rows() - 1) * 5.0f};
    assert(GridContainsCellCenter(stock, first));
    const Point beyond{first.x + 10, 0, first.z};
    assert(!GridContainsCellCenter(stock, beyond));
    const auto fixed = ExpandGrid(stock, std::span(&beyond, 1), FieldEdge::maxX);
    assert(!GridContainsCellCenter(fixed, beyond));
    const auto expanded = ExpandGrid(stock, std::span(&beyond, 1), FieldEdge::minX);
    assert(GridContainsCellCenter(expanded, beyond));
    assert(GridContainsCellCenter(expanded, first));
    assert(!GridContainsCellCenter(expanded, {first.x + 5, 0, first.z}));
}

void TestRectangleSelection()
{
    using namespace custom_fields;
    const PaintedCells expected{{-1, 2}, {-1, 3}, {0, 2}, {0, 3}, {1, 2}, {1, 3}};
    assert(SelectRectangle(-1, 2, 1, 3, 6, 3, 2) == expected);
    assert(SelectRectangle(1, 3, -1, 2, 6, 3, 2) == expected);
    assert(SelectRectangle(-1, 3, 1, 2, 6, 3, 2) == expected);
    assert(SelectRectangle(1, 2, -1, 3, 6, 3, 2) == expected);
    assert(SelectRectangle(-1, 2, 1, 3, 5, 3, 2).empty());
    assert(SelectRectangle(-1, 2, 1, 3, 6, 2, 2).empty());
    assert(SelectRectangle(-1, 2, 1, 3, 6, 3, 1).empty());
    assert(SelectRectangle(0, 0, 0, 0, 0, 1, 1).empty());
    assert(SelectRectangle(INT_MIN, 0, INT_MAX, 0, 100, 100, 100).empty());
    PaintedCells existing{{0, 2}, {7, 7}};
    existing.insert(expected.begin(), expected.end());
    assert(existing.size() == 7);
}

void TestDrawnBoundary()
{
    using namespace custom_fields;
    const std::array lShape{
        Point{-1, 0, -1}, Point{31, 0, -1}, Point{31, 0, 21},
        Point{19, 0, 21}, Point{19, 0, 11}, Point{-1, 0, 11}
    };
    const std::array crossed{
        Point{0, 0, 0}, Point{30, 0, 30}, Point{30, 0, 0}, Point{0, 0, 30}
    };
    assert(IsSimpleBoundary(lShape));
    assert(!IsSimpleBoundary(crossed));
    assert(BoundaryContains(lShape, {19, 0, 15}));
    assert(!BoundaryContains(lShape, {10, 0, 15}));

    std::array<Point, 12> grid{};
    std::array<Point, grid.size() * detailPointsPerCell> detail{};
    for (std::size_t i = 0; i < grid.size(); ++i) {
        grid[i] = {static_cast<float>(i % 4) * 10, 0, static_cast<float>(i / 4) * 10};
        detail[i * detailPointsPerCell].y = static_cast<float>(i);
    }

    const auto distant = ClipBoundary(grid, detail, lShape, {70, 0, 0});
    assert(distant.result == BoundaryResult::noEntrance && distant.kept == grid.size());
    const auto result = ClipBoundary(grid, detail, lShape, {31, 0, 10});
    assert(result.result == BoundaryResult::valid && result.kept == 10);
    assert(grid[8].x == 20 && grid[8].z == 20);
    assert(detail[8 * detailPointsPerCell].y == 10);

    const std::array rectangle{
        Point{-1, 0, -1}, Point{31, 0, -1}, Point{31, 0, 21}, Point{-1, 0, 21}
    };
    std::array split{Point{0, 0, 0}, Point{0, 0, 10}, Point{30, 0, 0}, Point{30, 0, 10}};
    const auto islands = ClipBoundary(split, {}, rectangle, {31, 0, 10});
    assert(islands.result == BoundaryResult::disconnected && islands.kept == split.size());
    const auto repaired = ClipBoundary(split, {}, rectangle, {31, 0, 10}, BoundaryMode::update);
    assert(repaired.result == BoundaryResult::valid && repaired.kept == 2);
    assert(split[0].x == 30 && split[1].x == 30);
}

void TestLargeField()
{
    using namespace custom_fields;
    assert(FindFieldTemplate("field_big") == &largeField);
    assert(FindFieldTemplate("field_medium") == &mediumField);
    assert(FindFieldTemplate("field_small") == nullptr);
    const std::array lShape{
        Point{-143, 0, -93}, Point{150, 0, -93}, Point{150, 0, 82},
        Point{0, 0, 82}, Point{0, 0, 15}, Point{-143, 0, 15}
    };
    const auto& bounds = largeField.grid;
    std::array<Point, largeField.grid.Columns() * largeField.grid.Rows()> grid{};
    std::size_t index = 0;
    for (int column = 0; column < bounds.Columns(); ++column) {
        for (int row = 0; row < bounds.Rows(); ++row) {
            grid[index++] = {bounds.maxX - 5.0f - 10.0f * static_cast<float>(column), 0,
                             bounds.maxZ - 5.0f - 10.0f * static_cast<float>(row)};
        }
    }
    const auto result = ClipBoundary(grid, {}, lShape, {largeField.entranceX, 0, 0});
    assert(result.result == BoundaryResult::valid);
    assert(result.kept > GridCellCount(mediumField.grid) && result.kept < grid.size());
}

void TestRoadAcrossField()
{
    using namespace custom_fields;
    const std::array outline{
        Point{-4, 0, -4}, Point{44, 0, -4}, Point{44, 0, 14}, Point{-4, 0, 14}
    };
    std::array cells{
        Point{0, 0, 0}, Point{0, 0, 10}, Point{10, 0, 0}, Point{10, 0, 10},
        Point{30, 0, 0}, Point{30, 0, 10}, Point{40, 0, 0}, Point{40, 0, 10}
    };
    // The stock scan stopped at the road at X=20. The full scan reaches the far side.
    const auto truncated = ClipBoundary(std::span(cells).first(4), {}, outline, {});
    assert(truncated.result == BoundaryResult::valid && truncated.kept == 4);
    const auto complete = ClipBoundary(cells, {}, outline, {});
    assert(complete.result == BoundaryResult::disconnected && complete.kept == cells.size());
}

void TestExpandedField()
{
    using namespace custom_fields;
    const std::array lShape{
        Point{-389, 0, -180}, Point{148, 0, -180}, Point{148, 0, 226},
        Point{-60, 0, 226}, Point{-60, 0, 100}, Point{-389, 0, 100}
    };
    const auto& stock = largeField.grid;
    const auto bounds = ExpandGrid(stock, lShape);
    assert(bounds.minX <= -389 && bounds.maxX == stock.maxX);
    assert(bounds.minZ <= -180 && bounds.maxZ >= 226);
    assert(std::abs(std::remainder(stock.minX - bounds.minX, 10.0f)) < 0.001f);
    assert(GridCellCount(bounds) > GridCellCount(stock));

    std::vector<Point> cells;
    cells.reserve(GridCellCount(bounds));
    const auto firstX = (bounds.minX + bounds.maxX) * 0.5f + (bounds.Columns() - 1) * 5.0f;
    const auto firstZ = (bounds.minZ + bounds.maxZ) * 0.5f + (bounds.Rows() - 1) * 5.0f;
    for (int column = 0; column < bounds.Columns(); ++column) {
        for (int row = 0; row < bounds.Rows(); ++row) {
            cells.push_back({firstX - 10.0f * column, 0, firstZ - 10.0f * row});
        }
    }
    const auto result = ClipBoundary(cells, {}, lShape, {largeField.entranceX, 0, 0});
    assert(result.result == BoundaryResult::valid);
    assert(result.kept > 4 * GridCellCount(stock) - 100 && result.kept < cells.size());

    std::vector<Point> detail(result.kept * detailPointsPerCell);
    const auto fallback = ClipToGrid(std::span(cells).first(result.kept), detail, {}, 1, 0, stock);
    assert(fallback == GridCellCount(stock));
}

void TestBoundaryStore()
{
    using namespace custom_fields;
    SavedBoundary record{17, R"(3635945659\large field)", {0, 8, 0}, 1, 0, largeField.grid,
                         {{-413, 8, -214}, {148, 8, -214}, {148, 8, 217}, {-413, 8, 217}}};
    record.grid = ExpandGrid(record.grid, record.points);
    SnapshotKey snapshot{};
    snapshot.back() = 192;
    std::ostringstream data;
    assert(WriteBoundaries(data, snapshot, std::span(&record, 1)));

    std::vector<SavedBoundary> restored;
    std::istringstream read(data.str());
    assert(ReadBoundaries(read, snapshot, restored));
    assert(restored.size() == 1 && restored.front().slot == 17 && restored.front().asset == record.asset);
    assert(restored.front().grid.minX == record.grid.minX && restored.front().grid.maxZ == record.grid.maxZ);
    assert(restored.front().points.front().x == record.points.front().x);
    auto otherSnapshot = snapshot;
    otherSnapshot[3] = 4;
    std::istringstream mismatch(data.str());
    assert(!ReadBoundaries(mismatch, otherSnapshot, restored) && restored.size() == 1);
    std::istringstream trailing(data.str() + "unrecognized record");
    assert(!ReadBoundaries(trailing, snapshot, restored));
    std::istringstream truncated(data.str().substr(0, data.str().size() - 3));
    assert(!ReadBoundaries(truncated, snapshot, restored));
    auto unsupported = data.str();
    unsupported[14] = '3';
    std::istringstream oldFormat(unsupported);
    assert(!ReadBoundaries(oldFormat, snapshot, restored));

    // A companion file written in the 0.7 format, with its original checksum.
    std::string legacy = "CUSTOM_FIELDS 1\n";
    for (std::size_t i = 0; i < SnapshotKey{}.size(); ++i) {
        legacy += "0 ";
    }
    legacy += "\n1\n7 field_medium 0 8 0 1 0 -78.33772 85.08827 -50.68408 45.31802 4\n"
              "-75 8 -40\n86 8 -40\n86 8 40\n-75 8 40\n38688890286594955\n";
    std::istringstream prior(legacy);
    assert(ReadBoundaries(prior, SnapshotKey{}, restored));
    assert(restored.size() == 1 && restored.front().asset == "field_medium");
}

void TestExpansionFromRoadEdges()
{
    using namespace custom_fields;
    const FieldGrid small{-30, 42, -20, 23};
    const Point bounds[]{{-120, 0, -160}, {160, 0, 180}};
    const Point entrances[]{{-31, 0, 0}, {44, 0, 0}, {0, 0, -22}, {0, 0, 24}};
    const FieldEdge edges[]{FieldEdge::minX, FieldEdge::maxX, FieldEdge::minZ, FieldEdge::maxZ};
    const FieldGrid expected[]{{-30, 162, -160, 183}, {-120, 42, -160, 183},
                               {-120, 162, -20, 183}, {-120, 162, -160, 23}};
    const Point center{};
    for (std::size_t i = 0; i < std::size(edges); ++i) {
        assert(EntranceEdge(entrances[i], center) == edges[i]);
        assert(OnFieldSide(small, edges[i], center, 0));
        assert(!OnFieldSide(small, edges[i], entrances[i], 0));
        const auto expanded = ExpandGrid(small, bounds, edges[i]);
        assert(expanded.minX == expected[i].minX && expanded.maxX == expected[i].maxX &&
               expanded.minZ == expected[i].minZ && expanded.maxZ == expected[i].maxZ);
        assert(IsExpandedGrid(expanded, small, edges[i]));
        assert(!IsExpandedGrid(expanded, small, edges[(i + 1) % std::size(edges)]));
        assert(GridCellCount(expanded) > GridCellCount(largeField.grid));
    }
}

void TestObstructionOverlap()
{
    using namespace custom_fields;
    const Point field[]{{-350, 0, -50}, {40, 0, -50}, {40, 0, 40},
                        {-200, 0, 40}, {-200, 0, 140}, {-350, 0, 140}};
    assert(BoundaryOverlaps(field, {-310, -280, 70, 90}));
    assert(BoundaryOverlaps(field, {-20, 20, -20, 20}));
    assert(BoundaryOverlaps(field, {-375, -340, 70, 100}));
    assert(BoundaryOverlaps(field, {-400, 50, 0, 10}));
    assert(!BoundaryOverlaps(field, {-150, -100, 70, 100}));
    assert(!BoundaryOverlaps(field, {-360, -351, 70, 100}));
}

void TestFieldCollisionIndex()
{
    using namespace custom_fields;
    const auto distance = [](const Point* a, const Point* b) {
        const float dx = a->x - b->x;
        const float dz = a->z - b->z;
        return std::sqrt(dx * dx + dz * dz);
    };
    for (const bool rotate : {false, true}) {
        std::vector<Point> cells;
        const auto position = [rotate](float x, float z) {
            return rotate ? Point{-z, 25, x} : Point{x, 25, z};
        };
        for (int x = -128; x < 128; ++x) {
            for (int z = -32; z < 32; ++z) {
                cells.push_back(position(x * 10.0f, z * 10.0f));
            }
        }
        assert(cells.size() == maxFieldCells);
        FieldCollisionIndex index;
        assert(index.Build(cells));
        for (const auto point : {position(-1290, 0), position(-1285, 0), position(0, 4),
                                 position(0, 5), position(0, 6), position(400, 400)}) {
            for (const float radius : {5.0f, 10.0f, 10.01f}) {
                const auto hit = [&](const Point& cell) {
                    return distance(&point, &cell) < radius;
                };
                const auto candidates = index.Candidates(point, radius);
                assert(candidates.size() <= 3 * 64);
                const bool expected = std::ranges::any_of(cells, hit);
                assert(std::ranges::any_of(candidates, hit) == expected);
                assert(index.HasCellWithin(point, radius, distance) == expected);
            }
        }
    }
}

void TestRemovedFieldCells()
{
    using namespace custom_fields;
    std::vector<Point> previous;
    for (int i = 0; i < 5636; ++i) {
        previous.push_back({static_cast<float>(i % 106) * 10, 10, static_cast<float>(i / 106) * 10});
    }

    auto current = previous;
    auto removed = previous;
    assert(KeepRemovedFieldCells(removed, current) == 0);

    current.erase(current.begin() + 17);
    current[50].y += 1;
    std::ranges::reverse(current);
    removed = previous;
    assert(KeepRemovedFieldCells(removed, current) == 2);
    assert(removed[0].x == previous[17].x && removed[0].y == previous[17].y);
    assert(removed[1].x == previous[51].x && removed[1].y == previous[51].y);

    std::array oldDuplicates{Point{0, 0, 0}, Point{1, 0, 0}, Point{-0.0f, 0, 0}};
    std::array newDuplicates{Point{0, 0, 0}, Point{0, 0, 0}};
    assert(KeepRemovedFieldCells(oldDuplicates, newDuplicates) == 1);
    assert(oldDuplicates[0].x == 1);
}

int main()
{
    TestPaintedCells();
    TestRectangleSelection();
    using namespace custom_fields;
    static_assert(FieldMachineLimit(0) == 0 && FieldMachineLimit(4.99) == 1);
    static_assert(FieldMachineLimit(5) == 2 && FieldMachineLimit(8.12) == 2 && FieldMachineLimit(9.99) == 2);
    static_assert(FieldMachineLimit(10) == 3 && FieldMachineLimit(15) == 4 && FieldMachineLimit(163.84) == 33);
    static_assert(FieldMachineLimit(10, 2, 3) == 3 && FieldMachineLimit(3, 2, 10) == 2);
    static_assert(FieldMachineLimit(10, 0, 3) == 0 && FieldMachineLimit(10, 5, 0) == 0);
    const Point origin{100.0f, 0.0f, 200.0f};
    // A 90-degree field rotation maps local X to world Z and local Z to negative world X.
    const CornerCut cut{origin, 0.0f, 1.0f, -1.0f, 0.0f, 0.0f, 0.0f};
    const std::array original{
        Point{105.0f, 0.0f, 195.0f},
        Point{95.0f, 0.0f, 195.0f},
        Point{95.0f, 0.0f, 205.0f},
        Point{105.0f, 0.0f, 205.0f}
    };
    auto cells = original;
    std::array<Point, original.size() * detailPointsPerCell> detail{};
    for (std::size_t i = 0; i < detail.size(); ++i) {
        detail[i].x = static_cast<float>(i);
    }

    assert(ClipCorner(cells, std::span(detail).first(detail.size() - 1), cut) == cells.size());
    assert(cells[1].z == original[1].z);
    assert(ClipCorner(cells, detail, cut) == 3);
    assert(cells[0].x == original[0].x && cells[0].z == original[0].z);
    assert(cells[1].x == original[2].x && cells[1].z == original[2].z);
    assert(cells[2].x == original[3].x && cells[2].z == original[3].z);
    for (std::size_t i = 0; i < detailPointsPerCell; ++i) {
        assert(detail[i].x == static_cast<float>(i));
        assert(detail[detailPointsPerCell + i].x == static_cast<float>(2 * detailPointsPerCell + i));
        assert(detail[2 * detailPointsPerCell + i].x == static_cast<float>(3 * detailPointsPerCell + i));
    }

    std::array rejected{original[1]};
    assert(ClipCorner(rejected, std::span(detail).first(detailPointsPerCell), cut) == rejected.size());
    assert(rejected[0].x == original[1].x && rejected[0].z == original[1].z);
    TestDrawnBoundary();
    TestLargeField();
    TestRoadAcrossField();
    TestExpandedField();
    TestExpansionFromRoadEdges();
    TestObstructionOverlap();
    TestFieldCollisionIndex();
    TestRemovedFieldCells();
    TestBoundaryStore();
}
