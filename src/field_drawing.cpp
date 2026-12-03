#include "field_drawing.h"
#include "native_call_hook.h"
#include "field_shape.h"
#include "tesmio_api.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace {

using custom_fields::Point;
using custom_fields::FieldGrid;

constexpr std::size_t placementCallRva = 0x3313C8;
constexpr std::size_t nativePlacementRva = 0x2D77C0;
constexpr unsigned char placementCall[] = {0xE8, 0xF3, 0x63, 0xFA, 0xFF};
constexpr std::size_t interfaceCallRva = 0x4A8FC7;
constexpr std::size_t nativeInterfaceRva = 0x3367F0;
constexpr unsigned char interfaceCall[] = {0xE8, 0x24, 0xD8, 0xE8, 0xFF};
constexpr std::size_t worldRva = 0xA1EF20;
constexpr std::size_t worldReadyRva = 0x9DEC98;
constexpr std::size_t placementOriginOffset = 0xF9C;
constexpr std::size_t placementAngleOffset = 0xFC4;
constexpr std::size_t terrainCursorOffset = 0xFA8;
constexpr std::size_t inputRva = 0xA9EC50;
constexpr std::size_t mousePressSlotRva = 0x8B1958;
constexpr std::size_t sceneRva = 0x9DDC88;
constexpr std::size_t terrainOffset = 0xF78;
constexpr std::size_t terrainHeightSlotRva = 0x8B1060;
constexpr std::size_t fontManagerRva = 0x9E0FC0;
constexpr std::size_t fontRva = 0x9DF328;
constexpr std::size_t textSlotRva = 0x8B26C0;
constexpr std::size_t printAllTextsSlotRva = 0x8B1910;
constexpr std::size_t cameraRva = 0xA34DD0;
constexpr std::size_t cameraProjectionOffset = 0xC8;
constexpr std::size_t screenWidthRva = 0x9E0374;
constexpr std::size_t screenHeightRva = 0x9E0370;
constexpr std::size_t panelRva = 0xA08070;
constexpr std::size_t panelBeginSlotRva = 0x8B19B8;
constexpr std::size_t panelDrawSlotRva = 0x8B1900;
constexpr std::size_t panelEndSlotRva = 0x8B1998;
constexpr std::size_t panelRotationSlotRva = 0x8B2050;
constexpr std::size_t shaderRva = 0xA34DC8;
constexpr std::size_t whiteTextureRva = 0xA2ABE8;
constexpr std::size_t setTextureSlot = 14;
constexpr std::size_t panelSizeOffset = 0x288;
constexpr std::size_t panelPositionOffset = 0x290;
constexpr std::size_t panelRotationCenterOffset = 0x29C;
constexpr std::size_t panelRotationOffset = 0x2A8;
constexpr std::size_t panelColorOffset = 0x2AC;
constexpr std::size_t panelWhiteOverlayOffset = 0x2BC;
constexpr std::size_t panelStateSize = 0x38;
constexpr std::size_t panelZoomCenterOffset = 0x6730;
constexpr std::size_t panelZoomOffset = 0x673C;
constexpr std::size_t panelClipOffset = 0x6740;
constexpr std::uint32_t guideColor = 0xA08095A6;
constexpr std::uint32_t boundaryColor = 0xFFFFFFFF;
constexpr std::uint32_t cursorColor = 0xFF25DFFF;
constexpr std::uint32_t entranceColor = 0xFFFFDA3B;
constexpr std::uint32_t errorColor = 0xFFFF7060;
constexpr std::uint32_t outlineColor = 0xFF101218;
constexpr float guideMargin = 4.0f;
constexpr float minimumClipW = 0.01f;
constexpr float boundaryWidth = 5.0f;
constexpr float boundaryBorder = 8.0f;

using PlaceBuilding = void (*)(void*, const void*, bool, bool, std::uintptr_t, int, bool, bool);
using MousePress = bool (*)(void*);
using TerrainHeight = float (*)(void*, const Point*);
using PrintText = void (*)(void*, void*, float, float, std::uint32_t, const wchar_t*);
using PrintAllTexts = void (*)(void*, const char*);
using RenderInterface = std::int64_t (*)(void*);
using BeginPanel = void (*)(void*, const char*, bool);
using DrawPanel = void (*)(void*, float, float, float, float, float, bool);
using EndPanel = void (*)(void*);
using PanelRotation = void (*)(float*, const float*);
using SetTexture = void (*)(void*, unsigned, void*);

const TsmHost* host = nullptr;
PlaceBuilding originalPlacement = nullptr;
MousePress mousePress = nullptr;
TerrainHeight terrainHeight = nullptr;
PrintText printText = nullptr;
PrintAllTexts printAllTexts = nullptr;
RenderInterface originalInterface = nullptr;
BeginPanel beginPanel = nullptr;
DrawPanel drawPanel = nullptr;
EndPanel endPanel = nullptr;
PanelRotation panelRotation = nullptr;
bool extendedFields = false;
custom_fields::KeyBinding drawKey{VK_F8, false, false};
int maxDrawDimension = 4000;

struct Input {
    bool pin;
    bool left;
    bool undo;
    bool review;
    bool cancel;
};

struct FieldPose {
    Point origin;
    float angle;
    NativeFieldType field;
};

struct Draft {
    FieldPose pose;
    Point pinnedCursor;
    FieldGrid grid;
    std::array<Point, custom_fields::maxBoundaryPoints> points;
    std::size_t count;
    bool active;
    bool reviewing;
    bool outlineSubmitted;
    const wchar_t* message;
    Point cursor;
};

Draft draft{};
Input previousInput{};
ULONGLONG previousPlacementCall = 0;
std::atomic_bool pendingReset = false;
std::atomic<const wchar_t*> notice = nullptr;
std::atomic<ULONGLONG> noticeUntil = 0;
thread_local DrawnFieldPlacement* activePlacement = nullptr;

bool KeyDown(int key)
{
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}

bool BindingDown(const custom_fields::KeyBinding& binding)
{
    return KeyDown(binding.key) && KeyDown(VK_CONTROL) == binding.ctrl && KeyDown(VK_MENU) == binding.alt;
}

bool GameHasFocus()
{
    const auto window = GetForegroundWindow();
    DWORD process = 0;
    return window && GetWindowThreadProcessId(window, &process) != 0 && process == GetCurrentProcessId();
}

Input ReadInput()
{
    if (!GameHasFocus()) {
        return {};
    }
    return {BindingDown(drawKey), mousePress(host->exeBase + inputRva), KeyDown(VK_BACK),
            KeyDown(VK_RETURN), KeyDown(VK_ESCAPE)};
}

bool ValidPoint(const Point& point)
{
    return std::abs(point.x) < 40000 && std::abs(point.y) < 10000 &&
        std::abs(point.z) < 40000 && (point.x != 0 || point.z != 0);
}

bool ReadToolState(const void* world, const void* type, FieldPose& pose, Point& cursor)
{
    __try {
        if (world != host->exeBase + worldRva || !host->exeBase[worldReadyRva]) {
            return false;
        }
        if (!ReadNativeFieldType(type, pose.field)) {
            return false;
        }
        const auto* data = static_cast<const unsigned char*>(world);
        std::memcpy(&pose.origin, data + placementOriginOffset, sizeof(pose.origin));
        std::memcpy(&pose.angle, data + placementAngleOffset, sizeof(pose.angle));
        std::memcpy(&cursor, data + terrainCursorOffset, sizeof(cursor));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

Point FromField(const FieldPose& pose, float x, float z)
{
    const auto sine = std::sin(pose.angle);
    const auto cosine = std::cos(pose.angle);
    return {pose.origin.x + x * cosine + z * sine, pose.origin.y,
            pose.origin.z - x * sine + z * cosine};
}

Point ToField(const FieldPose& pose, const Point& point)
{
    const auto dx = point.x - pose.origin.x;
    const auto dz = point.z - pose.origin.z;
    const auto sine = std::sin(pose.angle);
    const auto cosine = std::cos(pose.angle);
    return {dx * cosine - dz * sine, point.y, dx * sine + dz * cosine};
}

bool CanDrawAt(const FieldPose& pose, const Point& point)
{
    const auto local = ToField(pose, point);
    const auto& stock = pose.field.grid;
    if (extendedFields) {
        return custom_fields::OnFieldSide(stock, pose.field.edge, local, guideMargin);
    }
    return local.x >= stock.minX - guideMargin && local.x <= stock.maxX + guideMargin &&
        local.z >= stock.minZ - guideMargin && local.z <= stock.maxZ + guideMargin;
}

void UpdateDraftGrid()
{
    const auto& field = draft.pose.field;
    const auto& stock = field.grid;
    draft.grid = stock;
    if (extendedFields) {
        std::array<Point, custom_fields::maxBoundaryPoints> local{};
        for (std::size_t i = 0; i < draft.count; ++i) {
            local[i] = ToField(draft.pose, draft.points[i]);
        }
        draft.grid = custom_fields::ExpandGrid(stock, std::span(local).first(draft.count), field.edge);
    }
}

void AddPoint(const Point& cursor)
{
    if (!ValidPoint(cursor) || !CanDrawAt(draft.pose, cursor)) {
        draft.message = extendedFields
            ? L"Draw on the field side of the road entrance." : L"Choose a point inside the guide.";
        return;
    }
    if (draft.count == draft.points.size()) {
        draft.message = L"The boundary can have up to 256 points.";
        return;
    }
    if (draft.count) {
        const auto& last = draft.points[draft.count - 1];
        const auto dx = cursor.x - last.x;
        const auto dz = cursor.z - last.z;
        if (dx * dx + dz * dz < 0.25f) {
            return;
        }
    }
    draft.points[draft.count++] = cursor;
    UpdateDraftGrid();
    draft.message = nullptr;
    host->log("custom-fields-draw point %zu at (%.2f,%.2f,%.2f)",
              draft.count, cursor.x, cursor.y, cursor.z);
}

void ReviewBoundary()
{
    const auto vertices = std::span(draft.points).first(draft.count);
    if (!custom_fields::IsSimpleBoundary(vertices)) {
        draft.message = L"Use at least three points. Edges must not cross.";
        return;
    }

    // Sample the selected field on the native 10 m grid. This draft
    // estimate excludes the game's terrain and obstruction checks.
    if (draft.grid.maxX - draft.grid.minX > maxDrawDimension ||
        draft.grid.maxZ - draft.grid.minZ > maxDrawDimension) {
        draft.message = L"The field exceeds the configured maximum dimension.";
        return;
    }
    const auto size = custom_fields::GridCellCount(draft.grid);
    if (size > custom_fields::maxFieldCells) {
        draft.message = L"The field covers too much of the map grid. Move its farthest points closer.";
        return;
    }
    const auto& entrance = draft.pose.field.entrance;
    const auto& grid = draft.grid;
    // At most 16,384 cells. This array is used only while reviewing a boundary.
    std::array<Point, custom_fields::maxFieldCells> cells;
    std::size_t index = 0;
    const float firstX = (grid.minX + grid.maxX) * 0.5f + (grid.Columns() - 1) * 5.0f;
    const float firstZ = (grid.minZ + grid.maxZ) * 0.5f + (grid.Rows() - 1) * 5.0f;
    for (int column = 0; column < grid.Columns(); ++column) {
        for (int row = 0; row < grid.Rows(); ++row) {
            cells[index++] = FromField(draft.pose, firstX - 10.0f * static_cast<float>(column),
                                       firstZ - 10.0f * static_cast<float>(row));
        }
    }
    const auto clip = custom_fields::ClipBoundary(std::span(cells).first(index), {}, vertices,
                                                   FromField(draft.pose, entrance.x, entrance.z));
    switch (clip.result) {
        case custom_fields::BoundaryResult::invalid:
            draft.message = L"Draw a larger field.";
            return;
        case custom_fields::BoundaryResult::noEntrance:
            draft.message = L"Extend the boundary to the marked entrance.";
            return;
        case custom_fields::BoundaryResult::disconnected:
            draft.message = L"Make the field one connected area.";
            return;
        case custom_fields::BoundaryResult::valid:
            break;
    }
    draft.reviewing = true;
    draft.message = nullptr;
    host->log("custom-fields-draw boundary preview closed: %zu points, %zu estimated cells, %d x %d grid",
              draft.count, clip.kept, grid.Columns(), grid.Rows());
}

struct ScreenPoint {
    float x;
    float y;
};

struct ClipPoint {
    float x;
    float y;
    float w;
};

struct Overlay {
    unsigned char* panel;
    float view[16];
    float projection[16];
    float width;
    float height;
    float zoom;
    ScreenPoint zoomCenter;
    unsigned strokes;
};

ClipPoint ToClip(const Overlay& overlay, const Point& point)
{
    float eye[3]{};
    float clip[4]{};
    for (std::size_t i = 0; i < std::size(eye); ++i) {
        eye[i] = point.x * overlay.view[i] + (point.y + 0.2f) * overlay.view[4 + i] +
            point.z * overlay.view[8 + i] + overlay.view[12 + i];
    }
    for (std::size_t i = 0; i < std::size(clip); ++i) {
        clip[i] = eye[0] * overlay.projection[i] + eye[1] * overlay.projection[4 + i] +
            eye[2] * overlay.projection[8 + i] + overlay.projection[12 + i];
    }
    return {clip[0], clip[1], clip[3]};
}

bool Finite(const ClipPoint& point)
{
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.w);
}

ScreenPoint ToScreen(const Overlay& overlay, const ClipPoint& point)
{
    return {(1.0f + point.x / point.w) * overlay.width * 0.5f,
            (1.0f - point.y / point.w) * overlay.height * 0.5f};
}

bool Project(const Overlay& overlay, const Point& point, ScreenPoint& output)
{
    const auto clip = ToClip(overlay, point);
    if (!Finite(clip) || clip.w < minimumClipW) {
        return false;
    }
    output = ToScreen(overlay, clip);
    return std::isfinite(output.x) && std::isfinite(output.y);
}

bool ProjectSegment(const Overlay& overlay, const Point& from, const Point& to,
                    ScreenPoint& start, ScreenPoint& end)
{
    const auto a = ToClip(overlay, from);
    const auto b = ToClip(overlay, to);
    if (!Finite(a) || !Finite(b)) {
        return false;
    }

    // Clip before the perspective divide so a point behind the camera
    // does not hide the visible part of its edge.
    const float distancesA[]{a.w - minimumClipW, a.w + a.x, a.w - a.x, a.w + a.y, a.w - a.y};
    const float distancesB[]{b.w - minimumClipW, b.w + b.x, b.w - b.x, b.w + b.y, b.w - b.y};
    float first = 0.0f;
    float last = 1.0f;
    for (std::size_t i = 0; i < std::size(distancesA); ++i) {
        const auto d0 = distancesA[i];
        const auto d1 = distancesB[i];
        if (d0 < 0 && d1 < 0) {
            return false;
        }
        if (d0 < 0) {
            first = std::max(first, d0 / (d0 - d1));
        } else if (d1 < 0) {
            last = std::min(last, d0 / (d0 - d1));
        }
    }
    if (first > last) {
        return false;
    }

    const auto interpolate = [&](float t) {
        return ClipPoint{std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t),
                         std::max(minimumClipW, std::lerp(a.w, b.w, t))};
    };
    start = ToScreen(overlay, interpolate(first));
    end = ToScreen(overlay, interpolate(last));
    return true;
}

void PanelRectangle(Overlay& overlay, ScreenPoint center, float width, float height,
                    float angle, std::uint32_t color)
{
    const float size[] = {width / overlay.zoom, height / overlay.zoom};
    const float position[] = {
        overlay.zoomCenter.x + (center.x - overlay.zoomCenter.x) / overlay.zoom,
        overlay.zoomCenter.y + (center.y - overlay.zoomCenter.y) / overlay.zoom, 0
    };
    const float rgba[] = {static_cast<float>((color >> 16) & 255) / 255,
                          static_cast<float>((color >> 8) & 255) / 255,
                          static_cast<float>(color & 255) / 255,
                          static_cast<float>(color >> 24) / 255};
    std::memcpy(overlay.panel + panelSizeOffset, size, sizeof(size));
    std::memcpy(overlay.panel + panelPositionOffset, position, sizeof(position));
    std::memcpy(overlay.panel + panelRotationOffset, &angle, sizeof(angle));
    std::memcpy(overlay.panel + panelColorOffset, rgba, sizeof(rgba));
    // Sample the opaque center of the game's white texture.
    constexpr float sample = 0.5f;
    drawPanel(overlay.panel, sample, sample, sample, sample, 0, true);
    ++overlay.strokes;
}

bool OnScreen(const Overlay& overlay, ScreenPoint point, float margin = 0)
{
    return point.x >= -margin && point.x <= overlay.width + margin &&
        point.y >= -margin && point.y <= overlay.height + margin;
}

void ScreenLine(Overlay& overlay, ScreenPoint a, ScreenPoint b, std::uint32_t color, float width,
                float cap)
{
    const auto length = std::hypot(b.x - a.x, b.y - a.y);
    if (length < 0.5f) {
        return;
    }
    const ScreenPoint center{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
    float direction[] = {(b.x - a.x) / length, 0, (a.y - b.y) / length};
    panelRotation(direction, direction);
    PanelRectangle(overlay, center, width, length + cap, direction[1], color);
}

void Line(Overlay& overlay, const Point& from, const Point& to, std::uint32_t color,
          float width)
{
    ScreenPoint a{}, b{};
    if (ProjectSegment(overlay, from, to, a, b)) {
        ScreenLine(overlay, a, b, color, width, width);
    }
}

void DrawGuide(Overlay& overlay)
{
    const auto& pose = draft.pose;
    const auto& grid = draft.grid;
    const Point guide[] = {
        FromField(pose, grid.minX - guideMargin, grid.minZ - guideMargin),
        FromField(pose, grid.maxX + guideMargin, grid.minZ - guideMargin),
        FromField(pose, grid.maxX + guideMargin, grid.maxZ + guideMargin),
        FromField(pose, grid.minX - guideMargin, grid.maxZ + guideMargin)
    };
    for (std::size_t i = 0; i < std::size(guide); ++i) {
        Line(overlay, guide[i], guide[(i + 1) % std::size(guide)], guideColor, 2.0f);
    }
}

void DrawBoundary(Overlay& overlay)
{
    if (!draft.count) {
        return;
    }

    if (!draft.reviewing && ValidPoint(draft.cursor)) {
        const auto color = CanDrawAt(draft.pose, draft.cursor) ? cursorColor : errorColor;
        Line(overlay, draft.points[draft.count - 1], draft.cursor, outlineColor, 8.0f);
        Line(overlay, draft.points[draft.count - 1], draft.cursor, color, 3.0f);
    }

    // Draw the border for every edge before drawing the white strokes.
    // This keeps neighboring edges and point markers from cutting through the line.
    for (const bool border : {true, false}) {
        const auto color = border ? outlineColor : boundaryColor;
        const auto width = boundaryWidth + (border ? boundaryBorder : 0.0f);
        for (std::size_t i = 1; i < draft.count; ++i) {
            Line(overlay, draft.points[i - 1], draft.points[i], color, width);
        }
        if (draft.reviewing) {
            Line(overlay, draft.points[draft.count - 1], draft.points[0], color, width);
        }
        for (std::size_t i = 0; i < draft.count; ++i) {
            ScreenPoint point{};
            const auto size = width + 3.0f;
            if (Project(overlay, draft.points[i], point) && OnScreen(overlay, point, size * 0.5f)) {
                PanelRectangle(overlay, point, size, size, 0, color);
            }
        }
    }
}

Point GroundAt(float localX, float localZ)
{
    auto point = FromField(draft.pose, localX, localZ);
    if (terrainHeight) {
        const auto scene = *reinterpret_cast<const unsigned char* const*>(host->exeBase + sceneRva);
        const auto terrain = scene ? *reinterpret_cast<void* const*>(scene + terrainOffset) : nullptr;
        if (terrain) {
            const auto height = terrainHeight(terrain, &point);
            if (std::abs(height - point.y) < 30.0f) {
                point.y = height;
            }
        }
    }
    return point;
}

bool DrawEntrance(Overlay& overlay, ScreenPoint& caption)
{
    constexpr float badgeWidth = 144;
    constexpr float badgeHeight = 28;
    constexpr float inset = 8.0f;
    const auto& entrance = draft.pose.field.entrance;
    const auto& direction = draft.pose.field.inside;
    ScreenPoint pin{};
    if (!Project(overlay, GroundAt(entrance.x, entrance.z), pin) || !OnScreen(overlay, pin, 20.0f)) {
        return false;
    }

    const auto dx = direction.x - entrance.x;
    const auto dz = direction.z - entrance.z;
    const auto scale = 10.0f / std::hypot(dx, dz);
    ScreenPoint inside{};
    ScreenPoint labelAnchor{pin.x, pin.y - 28.0f};
    if (Project(overlay, GroundAt(entrance.x + dx * scale, entrance.z + dz * scale), inside)) {
        const auto length = std::hypot(inside.x - pin.x, inside.y - pin.y);
        if (length > 1.0f) {
            const ScreenPoint road{(pin.x - inside.x) / length, (pin.y - inside.y) / length};
            const ScreenPoint tail{pin.x + road.x * 56, pin.y + road.y * 56};
            const ScreenPoint tip{pin.x + road.x * 23, pin.y + road.y * 23};
            const ScreenPoint shoulder{tip.x + road.x * 13, tip.y + road.y * 13};
            const ScreenPoint leftWing{shoulder.x - road.y * 9, shoulder.y + road.x * 9};
            const ScreenPoint rightWing{shoulder.x + road.y * 9, shoulder.y - road.x * 9};
            for (const bool border : {true, false}) {
                const auto color = border ? outlineColor : entranceColor;
                const auto width = border ? 13.0f : 5.0f;
                ScreenLine(overlay, tail, tip, color, width, width);
                ScreenLine(overlay, leftWing, tip, color, width, width);
                ScreenLine(overlay, rightWing, tip, color, width, width);
            }
            labelAnchor = tail;
        }
    }

    constexpr float diamondAngle = 0.78539816f;
    PanelRectangle(overlay, pin, 32, 32, diamondAngle, outlineColor);
    PanelRectangle(overlay, pin, 24, 24, diamondAngle, entranceColor);
    PanelRectangle(overlay, pin, 10, 10, diamondAngle, outlineColor);
    PanelRectangle(overlay, pin, 4, 4, diamondAngle, boundaryColor);

    if (overlay.width < badgeWidth + 2 * inset || overlay.height < badgeHeight + 2 * inset) {
        return false;
    }

    const float halfWidth = badgeWidth * 0.5f;
    const float halfHeight = badgeHeight * 0.5f;
    const auto above = std::min(labelAnchor.y - halfHeight - 8.0f, pin.y - halfHeight - 24.0f);
    const auto below = std::max(labelAnchor.y + halfHeight + 8.0f, pin.y + halfHeight + 24.0f);
    const auto topLimit = inset + halfHeight;
    const auto bottomLimit = overlay.height - inset - halfHeight;
    const bool placeBelow = above < topLimit || (labelAnchor.y > pin.y && below <= bottomLimit);
    const ScreenPoint badge{
        std::clamp(labelAnchor.x, inset + halfWidth, overlay.width - inset - halfWidth),
        std::clamp(placeBelow ? below : above, topLimit, bottomLimit)
    };
    // At the viewport edge, the clamped badge can cover the entrance marker.
    if (std::abs(badge.x - pin.x) < halfWidth + 24 && std::abs(badge.y - pin.y) < halfHeight + 24) {
        return false;
    }
    PanelRectangle(overlay, badge, badgeWidth + 6, badgeHeight + 6, 0, outlineColor);
    PanelRectangle(overlay, badge, badgeWidth + 2, badgeHeight + 2, 0, entranceColor);
    PanelRectangle(overlay, badge, badgeWidth, badgeHeight, 0, outlineColor);
    caption = {badge.x - halfWidth + 9, badge.y - halfHeight + 5};
    return true;
}

void PrintAt(const wchar_t* message, float x, float y, std::uint32_t color);

template <typename Draw>
void WithOverlayPanel(Overlay& overlay, void* texture, void* shader, Draw draw)
{
    unsigned char previousPanelState[panelStateSize]{};
    float previousClip[4]{};
    std::memcpy(previousPanelState, overlay.panel + panelSizeOffset, sizeof(previousPanelState));
    std::memcpy(previousClip, overlay.panel + panelClipOffset, sizeof(previousClip));
    const float rotationCenter[3]{};
    const float whiteOverlay = 0;
    const float clip[]{-overlay.height, 2 * overlay.height, 0, 0};
    std::memcpy(overlay.panel + panelRotationCenterOffset, rotationCenter, sizeof(rotationCenter));
    std::memcpy(overlay.panel + panelWhiteOverlayOffset, &whiteOverlay, sizeof(whiteOverlay));
    std::memcpy(overlay.panel + panelClipOffset, clip, sizeof(clip));
    beginPanel(overlay.panel, nullptr, false);
    __try {
        const auto vtable = *reinterpret_cast<void***>(texture);
        reinterpret_cast<SetTexture>(vtable[setTextureSlot])(texture, 0, shader);
        draw();
    } __finally {
        endPanel(overlay.panel);
        std::memcpy(overlay.panel + panelClipOffset, previousClip, sizeof(previousClip));
        std::memcpy(overlay.panel + panelSizeOffset, previousPanelState, sizeof(previousPanelState));
    }
}

void DrawOverlay()
{
    __try {
        auto* base = host->exeBase;
        const auto camera = *reinterpret_cast<const unsigned char* const*>(base + cameraRva);
        auto* texture = *reinterpret_cast<void* const*>(base + whiteTextureRva);
        auto* shader = *reinterpret_cast<void* const*>(base + shaderRva);
        if (!camera || !texture || !shader) {
            return;
        }
        Overlay overlay{};
        overlay.panel = base + panelRva;
        overlay.width = static_cast<float>(*reinterpret_cast<const int*>(base + screenWidthRva));
        overlay.height = static_cast<float>(*reinterpret_cast<const int*>(base + screenHeightRva));
        if (overlay.width < 1 || overlay.height < 1) {
            return;
        }
        std::memcpy(overlay.view, camera, sizeof(overlay.view));
        std::memcpy(overlay.projection, camera + cameraProjectionOffset, sizeof(overlay.projection));
        std::memcpy(&overlay.zoom, overlay.panel + panelZoomOffset, sizeof(overlay.zoom));
        std::memcpy(&overlay.zoomCenter, overlay.panel + panelZoomCenterOffset, sizeof(overlay.zoomCenter));
        if (!(overlay.zoom > 1.0f)) {
            overlay.zoom = 1.0f;
        }
        ScreenPoint caption{};
        bool showCaption = false;
        WithOverlayPanel(overlay, texture, shader, [&] {
            DrawGuide(overlay);
            showCaption = DrawEntrance(overlay, caption);
        });
        if (showCaption) {
            PrintAt(L"Road entrance", caption.x, caption.y, boundaryColor);
            // The game has already drawn its queued text for this frame.
            printAllTexts(base + fontManagerRva, "Basic");
        }
        if (draft.count) {
            WithOverlayPanel(overlay, texture, shader, [&] { DrawBoundary(overlay); });
        }
        if (draft.active && overlay.strokes && !draft.outlineSubmitted) {
            draft.outlineSubmitted = true;
            host->log("custom-fields-draw outline submitted to the game interface");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            host->log("custom-fields-draw outline could not render");
        }
    }
}

std::int64_t DrawInterface(void* world)
{
    if (world == host->exeBase + worldRva && GetTickCount64() < noticeUntil.load()) {
        __try {
            if (const auto message = notice.load()) {
                PrintAt(message, 12.0f, 160.0f, errorColor);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            noticeUntil.store(0);
        }
    }
    const auto result = originalInterface(world);
    if (draft.active && world == host->exeBase + worldRva &&
        !pendingReset.load() && GetTickCount64() - previousPlacementCall < 250) {
        DrawOverlay();
    }
    return result;
}

void PrintAt(const wchar_t* message, float x, float y, std::uint32_t color)
{
    const auto font = *reinterpret_cast<void* const*>(host->exeBase + fontRva);
    if (font) {
        printText(host->exeBase + fontManagerRva, font, x, y, color, message);
    }
}

void DrawStatus()
{
    __try {
        if (!draft.active) {
            wchar_t message[100]{};
            wchar_t keyName[16]{};
            if (drawKey.key >= VK_F1 && drawKey.key <= VK_F12) {
                swprintf_s(keyName, L"F%d", drawKey.key - VK_F1 + 1);
            } else if ((drawKey.key >= 'A' && drawKey.key <= 'Z') || (drawKey.key >= '0' && drawKey.key <= '9')) {
                swprintf_s(keyName, L"%c", static_cast<wchar_t>(drawKey.key));
            } else if (drawKey.key != VK_CONTROL && drawKey.key != VK_MENU) {
                swprintf_s(keyName, L"%d", drawKey.key);
            }
            swprintf_s(message, L"Custom Fields: %s%s%s%s to set the entrance",
                       drawKey.ctrl ? L"CTRL" : L"", drawKey.alt ? (drawKey.ctrl ? L"+ALT" : L"ALT") : L"",
                       keyName[0] && (drawKey.ctrl || drawKey.alt) ? L"+" : L"", keyName);
            PrintAt(message, 12.0f, 116.0f, boundaryColor);
        } else {
            PrintAt(draft.reviewing
                      ? L"Click to place the field. Enter to edit. Esc to cancel."
                      : L"Click to add a point. Backspace to undo. Enter to close. Esc to cancel.",
                    12.0f, 116.0f, boundaryColor);
        }
        if (draft.message) {
            PrintAt(draft.message, 12.0f, 138.0f, errorColor);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Keep drawing faults local to the preview.
    }
}

void CallPlacementAtEntrance(void* world, const void* type, bool third, bool fourth,
                             std::uintptr_t fifth, int sixth, bool seventh, bool eighth,
                             DrawnFieldPlacement& placement)
{
    auto* bytes = static_cast<unsigned char*>(world);
    FieldPose previous{};
    Point previousCursor{};
    std::memcpy(&previous.origin, bytes + placementOriginOffset, sizeof(previous.origin));
    std::memcpy(&previous.angle, bytes + placementAngleOffset, sizeof(previous.angle));
    std::memcpy(&previousCursor, bytes + terrainCursorOffset, sizeof(previousCursor));
    const auto priorPlacement = activePlacement;
    activePlacement = &placement;
    __try {
        std::memcpy(bytes + placementOriginOffset, &draft.pose.origin, sizeof(draft.pose.origin));
        std::memcpy(bytes + placementAngleOffset, &draft.pose.angle, sizeof(draft.pose.angle));
        std::memcpy(bytes + terrainCursorOffset, &draft.pinnedCursor, sizeof(draft.pinnedCursor));
        originalPlacement(world, type, third, fourth, fifth, sixth, seventh, eighth);
    } __finally {
        std::memcpy(bytes + placementOriginOffset, &previous.origin, sizeof(previous.origin));
        std::memcpy(bytes + placementAngleOffset, &previous.angle, sizeof(previous.angle));
        std::memcpy(bytes + terrainCursorOffset, &previousCursor, sizeof(previousCursor));
        activePlacement = priorPlacement;
    }
}

void PlaceDrawnField(void* world, const void* type, bool third, bool fourth,
                     std::uintptr_t fifth, int sixth, bool seventh, bool eighth)
{
    std::vector<const void*> previousFields;
    if (!CaptureNativeFields(world, previousFields)) {
        draft.message = L"The game field list is unavailable. Try again.";
        return;
    }
    const auto& entrance = draft.pose.field.entrance;
    DrawnFieldPlacement placement{std::span(draft.points).first(draft.count),
                                  FromField(draft.pose, entrance.x, entrance.z), draft.grid};
    CallPlacementAtEntrance(world, type, third, fourth, fifth, sixth, seventh, eighth, placement);
    if (placement.applied) {
        host->log("custom-fields-draw placed a field with %zu cells", placement.kept);
        draft = {};
    } else if (placement.rebuilt) {
        if (RemoveRejectedField(world, placement.createdField, previousFields)) {
            host->log("custom-fields-draw removed the provisional field after rejecting its boundary");
            draft.reviewing = false;
            draft.message = placement.issue ? placement.issue : L"The game refused the boundary. Change the outline.";
        } else {
            host->log("custom-fields-draw could not remove the field after rejecting its boundary");
            draft = {};
            draft.message = L"The game may have left a field. Check the entrance before you retry.";
        }
    } else {
        draft.message = L"The game refused placement. Check the entrance and ground.";
        host->log("custom-fields-draw the game did not rebuild a field after confirmation");
    }
}

void HandlePlacement(void* world, const void* type, bool third, bool fourth,
                     std::uintptr_t fifth, int sixth, bool seventh, bool eighth)
{
    const auto now = GetTickCount64();
    if (pendingReset.exchange(false) || now - previousPlacementCall > 2000) {
        draft = {};
        previousInput = ReadInput();
    }
    previousPlacementCall = now;
    FieldPose pose{};
    Point cursor{};
    if (!ReadToolState(world, type, pose, cursor)) {
        draft = {};
        originalPlacement(world, type, third, fourth, fifth, sixth, seventh, eighth);
        return;
    }

    const auto input = ReadInput();
    const auto prior = previousInput;
    previousInput = input;
    if (draft.active && draft.pose.field.asset != pose.field.asset) {
        draft = {};
    }
    const bool validPose = ValidPoint(pose.origin) && std::isfinite(pose.angle);
    const bool canPin = validPose && ValidPoint(cursor);
    if (!draft.active && input.pin && !prior.pin && !input.left && canPin) {
        draft = {};
        draft.pose = pose;
        draft.pinnedCursor = cursor;
        draft.active = true;
        UpdateDraftGrid();
        host->log("custom-fields-draw %s entrance pinned at (%.2f,%.2f,%.2f), angle %.4f",
                  pose.field.asset.data(), pose.origin.x, pose.origin.y, pose.origin.z, pose.angle);
    }
    if (draft.active && (input.cancel || !GameHasFocus())) {
        draft = {};
        return;
    }
    if (!draft.active) {
        originalPlacement(world, type, third, fourth, fifth, sixth, seventh, eighth);
        DrawStatus();
        return;
    }

    if (!draft.reviewing && validPose && input.left && !prior.left) {
        AddPoint(cursor);
    }
    if (!draft.reviewing && input.undo && !prior.undo && draft.count) {
        --draft.count;
        UpdateDraftGrid();
        draft.message = nullptr;
    }
    if (input.review && !prior.review) {
        if (draft.reviewing) {
            draft.reviewing = false;
        } else {
            ReviewBoundary();
        }
    }

    if (draft.reviewing && prior.review == input.review && input.left && !prior.left) {
        PlaceDrawnField(world, type, third, fourth, fifth, sixth, seventh, eighth);
    }
    draft.cursor = validPose ? cursor : Point{};
    DrawStatus();
}

template <typename Method>
bool Bind(std::size_t rva, const char* symbol, Method& method)
{
    const auto slot = host->findIatSlot(host->exeModule, "C3DDLL64.dll", symbol);
    if (slot != reinterpret_cast<void**>(host->exeBase + rva) || !*slot) {
        host->log("custom-fields-draw binding unavailable at %zX", rva);
        return false;
    }
    method = reinterpret_cast<Method>(*slot);
    return true;
}

} // namespace

DrawnFieldPlacement* CurrentDrawnFieldPlacement()
{
    return activePlacement;
}

void ResetFieldDrawing()
{
    pendingReset.store(true);
    noticeUntil.store(0);
}

void NotifyFieldDrawing(const wchar_t* message)
{
    notice.store(message);
    noticeUntil.store(GetTickCount64() + 15000);
}

bool StartFieldDrawing(const TsmHost& candidate, bool extended, custom_fields::KeyBinding key, int dimension)
{
    constexpr auto required = offsetof(TsmHost, allocNear) + sizeof(TsmHost::allocNear);
    if (candidate.structSize < required || !candidate.allocNear || !candidate.findIatSlot) {
        return false;
    }
    host = &candidate;
    extendedFields = extended;
    drawKey = key;
    maxDrawDimension = dimension;
    if (!Bind(textSlotRva, "?PrintLeftUnicodeNoArg@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_W@Z", printText) ||
        !Bind(printAllTextsSlotRva, "?PrintAllTexts@C3D_FONTMANAGER@@QEAAXPEAD@Z", printAllTexts) ||
        !Bind(mousePressSlotRva, "?GetMouseLeftPress@C3D_INPUT@@QEAA_NXZ", mousePress) ||
        !Bind(panelBeginSlotRva, "?BeginDraw@C3D_PANEL2D@@QEAAXPEBD_N@Z", beginPanel) ||
        !Bind(panelDrawSlotRva, "?Draw@C3D_PANEL2D@@QEAAXMMMMM_N@Z", drawPanel) ||
        !Bind(panelEndSlotRva, "?EndDraw@C3D_PANEL2D@@QEAAXXZ", endPanel) ||
        !Bind(panelRotationSlotRva, "?C3DVec3GetRotationXY@@YAXPEAVC3DVECTOR3@@PEBV1@@Z", panelRotation)) {
        return false;
    }
    Bind(terrainHeightSlotRva, "?CollisionTerrainHeightOverPoint@C3D_TERRAIN@@QEAAMVC3DVECTOR3@@@Z", terrainHeight);
    originalInterface = reinterpret_cast<RenderInterface>(host->exeBase + nativeInterfaceRva);
    originalPlacement = reinterpret_cast<PlaceBuilding>(host->exeBase + nativePlacementRva);
    return HookNativeCall(*host, interfaceCallRva, interfaceCall, &DrawInterface) &&
        HookNativeCall(*host, placementCallRva, placementCall, &HandlePlacement);
}
