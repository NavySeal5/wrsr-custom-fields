#include "tesmio_api.h"
#include "field_drawing.h"
#include "field_snapshot.h"
#include "field_shape.h"
#include "native_call_hook.h"

#include <Windows.h>
#include <intrin.h>

#include <algorithm>
#include <cmath>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

extern "C" {
void FieldClipThunk();
void FieldRemovalScanThunk();
void FieldNeighborScanThunk();
void FieldPrimaryNeighborScanThunk();
void FieldAcceptedCellThunk();
void FieldGridThunk();
void FieldClippedAreaThunk();
void FieldFullAreaThunk();
void FieldFirstRowThunk();
void FieldBlockedRowThunk();
void FieldColumnThunk();
void FieldPrecheckThunk();
void FieldDispatchThunk();
void FieldSowingThunk();
void FieldHarvestThunk();
void* originalFieldSampleStep = nullptr;
void* originalFieldRemovalScan = nullptr;
void* fieldAfterRemovalScan = nullptr;
void* originalFieldNeighborScan = nullptr;
void* fieldAfterNeighborScan = nullptr;
void* originalFieldPrimaryNeighborScan = nullptr;
void* fieldAfterPrimaryNeighborScan = nullptr;
void* fieldAfterAcceptedCell = nullptr;
void* fieldAcceptedCellContextSlot = nullptr;
void* originalFieldGridStep = nullptr;
void* originalFieldClippedAreaStep = nullptr;
void* originalFieldFullAreaStep = nullptr;
void* originalFieldFirstRowStep = nullptr;
void* originalFieldBlockedRowStep = nullptr;
void* originalFieldColumnStep = nullptr;
void* nextFieldRowStep = nullptr;
void* originalFieldPrecheckStep = nullptr;
void* fieldScanAfterPrecheck = nullptr;
void* originalFieldDispatchStep = nullptr;
void* fieldDispatchAccepted = nullptr;
void* fieldDispatchRejected = nullptr;
void* originalFieldSowingStep = nullptr;
void* originalFieldHarvestStep = nullptr;
}

namespace {

static_assert(TSM_API_VERSION == 4);

using custom_fields::CornerCut;
using custom_fields::FieldGrid;
using custom_fields::Point;
using custom_fields::detailPointsPerCell;

constexpr char version[] = "0.9.11";
constexpr std::uint32_t imageTimestamp = 0x6B05A574;
constexpr std::size_t imageSize = 0xAE9000;
constexpr std::size_t fieldRebuildRva = 0x13AF20;
constexpr unsigned char fieldRebuildPrologue[] = {
    0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x8D, 0xAC, 0x24, 0x70, 0xEB, 0xFF, 0xFF
};
constexpr std::size_t fieldCollisionRva = 0x1425F0;
constexpr unsigned char fieldCollisionPrologue[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
    0x48, 0x89, 0x74, 0x24, 0x18
};
constexpr std::size_t fieldDistanceCallRva = 0x142774;
constexpr unsigned char fieldDistanceCall[] = {0xFF, 0x15, 0xBE, 0xF0, 0x76, 0x00};
constexpr std::size_t fieldDistanceImportRva = 0x8B1838;
constexpr std::size_t sampleStepRva = 0x13C54D;
constexpr unsigned char sampleStepInstructions[] = {
    0x41, 0xC6, 0x84, 0x24, 0x58, 0x0E, 0x00, 0x00, 0x00,
    0x49, 0x8B, 0x4D, 0x08, 0x49, 0x2B, 0x4D, 0x00
};
constexpr std::size_t removalScanRva = 0x13C5D1;
constexpr unsigned char removalScanInstructions[] = {
    0x41, 0x8B, 0xC5, 0x4C, 0x8D, 0x3C, 0x40, 0x49, 0xC1, 0xE7, 0x02, 0x0F, 0x1F, 0x40, 0x00
};
constexpr std::size_t afterRemovalScanRva = 0x13C659;
constexpr unsigned char afterRemovalScanInstructions[] = {
    0x4C, 0x8B, 0xBD, 0x88, 0x00, 0x00, 0x00, 0x48, 0xBB, 0xAB, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x2A
};
constexpr std::size_t sampleEqualityCallRva = 0x13C607;
constexpr unsigned char sampleEqualityCall[] = {0xFF, 0x15, 0x8B, 0x56, 0x77, 0x00};
constexpr std::size_t sampleEqualityImportRva = 0x8B1C98;
constexpr unsigned char sampleEqualityInstructions[] = {
    0xF3, 0x0F, 0x10, 0x01, 0x0F, 0x2E, 0x02, 0x7A, 0x1F, 0x75, 0x1D,
    0xF3, 0x0F, 0x10, 0x41, 0x04, 0x0F, 0x2E, 0x42, 0x04, 0x7A, 0x12, 0x75, 0x10,
    0xF3, 0x0F, 0x10, 0x41, 0x08, 0x0F, 0x2E, 0x42, 0x08, 0x7A, 0x05, 0x75, 0x03,
    0xB0, 0x01, 0xC3, 0x32, 0xC0, 0xC3
};
constexpr std::size_t neighborScanRva = 0x13D897;
constexpr unsigned char neighborScanInstructions[] = {
    0x49, 0x8B, 0x8F, 0x68, 0x0E, 0x00, 0x00, 0x49, 0x2B, 0x8F, 0x60, 0x0E, 0x00, 0x00
};
constexpr std::size_t afterNeighborScanRva = 0x13D92E;
constexpr unsigned char afterNeighborScanInstructions[] = {
    0x4C, 0x8B, 0xB5, 0x88, 0x00, 0x00, 0x00, 0x45, 0x84, 0xED
};
constexpr std::size_t neighborDistanceCallRva = 0x13D90D;
constexpr unsigned char neighborDistanceCall[] = {0xFF, 0x15, 0x25, 0x3F, 0x77, 0x00};
constexpr std::size_t primaryNeighborScanRva = 0x13D301;
constexpr unsigned char primaryNeighborScanInstructions[] = {
    0x49, 0x8B, 0x4D, 0x08, 0x49, 0x2B, 0x4D, 0x00,
    0x48, 0xB8, 0xAB, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x2A
};
constexpr std::size_t afterPrimaryNeighborScanRva = 0x13D3E2;
constexpr unsigned char afterPrimaryNeighborScanInstructions[] = {
    0x48, 0x8B, 0x85, 0xD0, 0x13, 0x00, 0x00, 0x0F, 0xB6, 0x95, 0xD7, 0x13, 0x00, 0x00
};
constexpr std::size_t primaryNeighborDistanceCallRva = 0x13D35B;
constexpr unsigned char primaryNeighborDistanceCall[] = {0xFF, 0x15, 0xD7, 0x44, 0x77, 0x00};
constexpr std::size_t gridStepRva = 0x13B006;
constexpr std::size_t clippedAreaStepRva = 0x13C8F5;
constexpr std::size_t fullAreaStepRva = 0x13CB5F;
constexpr std::size_t firstRowStepRva = 0x13B504;
constexpr std::size_t blockedRowStepRva = 0x13C142;
constexpr std::size_t columnStepRva = 0x13C151;
constexpr std::size_t nextRowStepRva = 0x13C0F4;
constexpr std::size_t precheckStepRva = 0x13B4C9;
constexpr std::size_t scanAfterPrecheckRva = 0x13B4FA;
constexpr unsigned char precheckInstructions[] = {0x8B, 0x5D, 0x1C, 0x89, 0x5D, 0x38};
constexpr unsigned char scanAfterPrecheckInstructions[] = {
    0x8B, 0x5D, 0x38, 0xEB, 0x02, 0x33, 0xFF, 0x8B, 0x4D, 0xDC
};
constexpr unsigned char firstRowInstructions[] = {
    0x44, 0x89, 0x75, 0x10, 0x8B, 0x75, 0x18, 0x81, 0xE6, 0x01, 0x00, 0x00, 0x80,
    0x89, 0x75, 0x2C
};
constexpr unsigned char blockedRowInstructions[] = {
    0xF3, 0x44, 0x0F, 0x10, 0x5D, 0x6C
};
constexpr unsigned char columnInstructions[] = {
    0x45, 0x85, 0xF6, 0x41, 0x0F, 0x49, 0xC6, 0x44, 0x8D, 0x71, 0xFF, 0x3B, 0xC1,
    0x44, 0x0F, 0x4C, 0xF0, 0xFF, 0x45, 0x18
};
constexpr unsigned char nextRowInstructions[] = {
    0x4C, 0x8B, 0x65, 0x08, 0x44, 0x8B, 0x75, 0x10, 0x83, 0x7D, 0x28, 0x00,
    0x75, 0x3B, 0x41, 0xFF, 0xC6
};
constexpr std::size_t acceptedCellRva = 0x13B83E;
constexpr unsigned char acceptedCellInstructions[] = {
    0xC6, 0x45, 0xB0, 0x01, 0xF2, 0x0F, 0x10, 0x45, 0xA0, 0x8B, 0x45, 0xA8,
    0x48, 0x8B, 0x0D, 0x37, 0x24, 0x8A, 0x00
};
constexpr std::size_t afterAcceptedCellRva = 0x13B851;
constexpr unsigned char afterAcceptedCellInstructions[] = {
    0x48, 0x8B, 0x89, 0x78, 0x0F, 0x00, 0x00, 0x85, 0xF6
};
constexpr std::size_t acceptedCellContextSlotRva = 0x9DDC88;
constexpr std::size_t removeFieldRva = 0x181190;
constexpr std::size_t removeFieldCallRva = 0x3CC913;
constexpr unsigned char removeFieldPrologue[] = {
    0x48, 0x8B, 0xC4, 0x44, 0x88, 0x48, 0x20, 0x44, 0x88, 0x40, 0x18,
    0x48, 0x89, 0x50, 0x10
};
constexpr unsigned char removeFieldCall[] = {
    0x48, 0x8B, 0x96, 0xD8, 0x1C, 0x01, 0x00, 0x41, 0xB1, 0x01,
    0x44, 0x88, 0x64, 0x24, 0x30, 0x45, 0x0F, 0xB6, 0xC1, 0x48,
    0x8B, 0xCE, 0x44, 0x88, 0x64, 0x24, 0x20, 0x48, 0x8B, 0x14,
    0xDA, 0xE8, 0x59, 0x48, 0xDB, 0xFF
};
constexpr unsigned char gridStepInstructions[] = {
    0xF3, 0x44, 0x0F, 0x10, 0x45, 0x64, 0xF3, 0x44, 0x0F, 0x5C, 0x45, 0x58,
    0xF3, 0x44, 0x0F, 0x11, 0x85, 0x80, 0x00, 0x00, 0x00
};
constexpr unsigned char areaStepInstructions[] = {
    0xF3, 0x0F, 0x10, 0x4D, 0x54, 0xF3, 0x0F, 0x5C, 0x4D, 0x48,
    0xF3, 0x0F, 0x5E, 0xCF
};
constexpr std::size_t placementReturnRva = 0x2F0454;
constexpr std::size_t terrainUpdateReturnRva = 0x3336CE;
constexpr std::size_t buildingCommitCallRva = 0x2F4E12;
constexpr std::size_t buildingCommitRva = 0x1A8D40;
constexpr unsigned char buildingCommitCall[] = {0xE8, 0x29, 0x3F, 0xEB, 0xFF};
constexpr std::size_t queueFieldUpdateRva = 0x13A5C0;
constexpr unsigned char queueFieldUpdateInstructions[] = {
    0x48, 0x89, 0x54, 0x24, 0x10, 0x48, 0x83, 0xEC, 0x28,
    0x48, 0x8B, 0x81, 0xF8, 0x1C, 0x01, 0x00, 0x48, 0x81, 0xC1, 0xF0, 0x1C, 0x01, 0x00
};
constexpr std::size_t worldRva = 0xA1EF20;
constexpr std::size_t fieldDispatchRva = 0x1899E9;
constexpr std::size_t fieldDispatchAcceptedRva = 0x189A03;
constexpr std::size_t fieldDispatchRejectedRva = 0x189ACD;
constexpr unsigned char fieldDispatchInstructions[] = {
    0x48, 0x8B, 0x87, 0x78, 0x0C, 0, 0, 0x48, 0x2B, 0x87, 0x70, 0x0C, 0, 0,
    0x48, 0xA9, 0xF8, 0xFF, 0xFF, 0xFF
};
constexpr unsigned char fieldDispatchAcceptedInstructions[] = {0x48, 0x8B, 0xD7, 0x41, 0x0F, 0x28, 0xF9};
constexpr unsigned char fieldDispatchRejectedInstructions[] = {0x48, 0x8B, 0x5C, 0x24, 0x50};
constexpr std::size_t fieldDispatchModeRva = 0x189B37;
constexpr unsigned char fieldDispatchModeInstructions[] = {
    0x83, 0xC8, 0xFF, 0x41, 0xC7, 0x84, 0x24, 0x08, 0x05, 0, 0, 0x66, 0x66, 0x1E, 0x41,
    0x41, 0x83, 0xFA, 0x01, 0xB9, 0x41, 0, 0, 0, 0x41, 0xB0, 0x01, 0x0F, 0x45, 0xC1,
    0x41, 0x0F, 0xB6, 0xD0, 0x49, 0x8B, 0xCC, 0x41, 0x89, 0x84, 0x24, 0x0C, 0x05, 0, 0
};
constexpr std::size_t fieldSowingRva = 0x1872C8;
constexpr unsigned char fieldSowingInstructions[] = {
    0xF3, 0x0F, 0x59, 0xF8, 0x0F, 0x28, 0xCF, 0xF3, 0x0F, 0x58, 0x8E, 0x44, 0x0E, 0, 0
};
constexpr std::size_t fieldHarvestRva = 0x187999;
constexpr unsigned char fieldHarvestInstructions[] = {
    0xF3, 0x44, 0x0F, 0x59, 0xE0, 0x41, 0x0F, 0x28, 0xC4, 0xF3, 0x0F, 0x58, 0x86, 0x48, 0x0E, 0, 0
};
constexpr std::size_t vehicleUnavailableRva = 0x6F56A0;
constexpr unsigned char vehicleUnavailableInstructions[] = {0x48, 0x83, 0xEC, 0x08, 0x0F, 0x57, 0xC0, 0x4C, 0x8B, 0xC1};
constexpr std::size_t vehicleArrivalRva = 0x6EB9C5;
constexpr unsigned char vehicleArrivalInstructions[] = {
    0x48, 0x8B, 0x93, 0x28, 0x05, 0, 0, 0x48, 0x8B, 0xCB, 0x48, 0x89, 0x93, 0xF0, 0x04, 0, 0
};
constexpr std::size_t vehicleRouteAdvanceRva = 0x6EB98A;
constexpr unsigned char vehicleRouteAdvanceInstructions[] = {
    0xFF, 0x81, 0x98, 0x06, 0, 0, 0x33, 0xFF, 0x4C, 0x8B, 0x81, 0x88, 0x06, 0, 0
};
constexpr std::size_t vehiclesAtBuildingOffset = 0xC70;
constexpr std::size_t vehicleTypeOffset = 0x1748;
constexpr std::size_t vehicleSkillsOffset = 0x8630;
constexpr std::size_t vehicleTargetBuildingOffset = 0x528;
constexpr std::size_t vehicleDestinationsOffset = 0x680;
constexpr std::size_t vehicleDestinationIndexOffset = 0x698;
constexpr std::size_t vehicleModeOffset = 0x50C;
constexpr std::size_t vehiclePathOffset = 0x738;
constexpr std::size_t vehiclePathIndexOffset = 0x768;
constexpr std::size_t fieldAreaOffset = 0xE30;
constexpr std::size_t manualSowingOffset = 0xE34;
constexpr std::size_t manualHarvestOffset = 0xE3C;
constexpr std::size_t machineSowingOffset = 0xE44;
constexpr std::size_t machineHarvestOffset = 0xE48;
constexpr std::size_t fieldTickRva = 0x186EB0;
constexpr std::size_t occupiedFieldTickCallRva = 0x1564F4;
constexpr unsigned char occupiedFieldTickCall[] = {0xE8, 0xB7, 0x09, 0x03, 0x00};
constexpr std::size_t fieldTickCallRva = 0x156A19;
constexpr unsigned char fieldTickCall[] = {0xE8, 0x92, 0x04, 0x03, 0x00};
constexpr std::size_t sowingScaleRva = 0x9515A8;
constexpr int sowingSkill = 1;
constexpr int harvestSkill = 0;
constexpr int sowingMode = 0x41;
constexpr int harvestingMode = -1;
constexpr std::size_t loadReturnRva = 0x45DCED;
constexpr std::size_t fieldTypeOffset = 0x318;
constexpr std::size_t typeCategoryOffset = 0x368;
constexpr std::uint32_t fieldCategory = 8;
constexpr std::size_t typeMeshOffset = 0x420;
constexpr std::size_t typeConnectionsOffset = 0x300;
constexpr std::size_t connectionSize = 0x60;
constexpr std::uint32_t roadConnection = 0;
constexpr std::size_t connectionEntranceOffset = 8;
constexpr std::size_t connectionInsideOffset = 0x14;
constexpr std::size_t typeCategoryCheckRva = 0x2D7AD3;
constexpr unsigned char typeCategoryCheck[] = {0x41, 0x83, 0xBE, 0x68, 0x03, 0, 0, 0x08};
constexpr std::size_t typeConnectionsCheckRva = 0x2D7F50;
constexpr unsigned char typeConnectionsCheck[] = {0x49, 0x8D, 0xBE, 0, 0x03, 0, 0};
constexpr std::size_t typeMeshCheckRva = 0x2D6A96;
constexpr unsigned char typeMeshCheck[] = {0x4C, 0x89, 0xB6, 0x20, 0x04, 0, 0};
constexpr std::size_t fieldSamplesOffset = 0xE60;
constexpr std::size_t fieldDetailOffset = 0xE78;
constexpr std::size_t fieldMatrixOffset = 0x320;
constexpr std::size_t fieldMeshOffset = 0x5D8;
constexpr std::size_t meshBoundsMinOffset = 0x74;
constexpr std::size_t meshBoundsMaxOffset = 0x80;
constexpr std::size_t maxSamples = 65536;
constexpr float testRadius = 18.0f;
constexpr float testHeightTolerance = 5.0f;
static_assert(sizeof(Point) == 12);

struct SampleRange {
    std::uintptr_t begin;
    std::uintptr_t end;
    std::uintptr_t capacity;
};

struct FieldSampleSummary {
    std::size_t count;
    Point min;
    Point max;
};

struct FieldKey;

struct SampleBackup {
    std::vector<Point> cells;
    std::vector<Point> detail;
};

struct MeshNeighborScan {
    custom_fields::FieldCollisionIndex index;
    bool attempted = false;
    bool ready = false;
    std::size_t indexedScans = 0;
};

struct ClipResult {
    const void* building;
    const char* status;
    std::size_t before;
    std::size_t after;
    DrawnFieldPlacement* drawn;
    const FieldGrid* grid;
    const FieldKey* field;
    const SampleBackup* backup;
    std::size_t emptyColumns;
    std::size_t preliminaryStops;
    bool compactedRemovedCells = false;
    MeshNeighborScan* meshNeighbors = nullptr;
    std::chrono::steady_clock::time_point finishedCellScan{};
    std::size_t skippedOutsideCells = 0;
};

struct FieldKey {
    const void* address;
    NativeFieldType type;
    Point origin;
    float localXWorldX;
    float localXWorldZ;
};

struct IndexedFieldSamples {
    SampleRange range;
    custom_fields::FieldCollisionIndex index;
};

struct PlacedBoundary {
    FieldKey field;
    std::array<Point, custom_fields::maxBoundaryPoints> points;
    std::size_t count;
    FieldGrid grid;
    std::shared_ptr<const IndexedFieldSamples> collision;
};

using RebuildField = void (*)(void*, void*, bool, bool, bool);
using RemoveField = void (*)(void*, void*, bool, bool, bool, bool, bool);
const TsmHost* host = nullptr;
RebuildField originalRebuild = nullptr;
RemoveField removeNativeField = nullptr;
using CheckFieldCollision = int (*)(void*, const void*, const Point*, const void*, float);
using FieldDistance = float (*)(const Point*, const Point*);
CheckFieldCollision originalFieldCollision = nullptr;
FieldDistance fieldDistance = nullptr;
Point testCenter{};
bool clipEnabled = false;
bool extendedEnabled = false;
bool fullScanEnabled = false;
thread_local ClipResult activeClip{};
bool fieldMachinesEnabled = false;
bool machineScalingRequested = true;
int hectaresPerMachine = 5;
int maximumMachines = 5;
int maximumDrawDimension = 4000;
custom_fields::KeyBinding customDrawKey{VK_F8, false, false};
struct MachineWorkReport {
    std::size_t working{};
    float originalRate{};
    float combinedRate{};
};
thread_local MachineWorkReport* currentWorkReport = nullptr;
std::vector<PlacedBoundary> placedBoundaries;
std::mutex placedBoundariesMutex;

bool InstallShortJump(std::size_t rva, const unsigned char (&expected)[6],
                      void (*callback)(), void*& original)
{
    constexpr auto required = offsetof(TsmHost, allocNear) + sizeof(TsmHost::allocNear);
    auto* site = host->exeBase + rva;
    constexpr auto stolen = sizeof(expected);
    constexpr std::size_t absoluteJumpSize = 14;
    if (host->structSize < required || !host->allocNear ||
        std::memcmp(site, expected, stolen) != 0) {
        return false;
    }

    // Keep the other entry points into these blocks intact.
    constexpr auto relaySize = absoluteJumpSize + stolen + absoluteJumpSize;
    auto* relay = host->allocNear(site, relaySize);
    if (!relay) {
        return false;
    }
    const auto distance = reinterpret_cast<std::intptr_t>(relay) -
        reinterpret_cast<std::intptr_t>(site + 5);
    if (distance < std::numeric_limits<std::int32_t>::min() ||
        distance > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }

    const unsigned char absoluteJump[]{0xFF, 0x25, 0, 0, 0, 0};
    auto* trampoline = relay + absoluteJumpSize;
    const auto resume = site + stolen;
    std::memcpy(relay, absoluteJump, sizeof(absoluteJump));
    std::memcpy(relay + sizeof(absoluteJump), &callback, sizeof(callback));
    std::memcpy(trampoline, expected, stolen);
    std::memcpy(trampoline + stolen, absoluteJump, sizeof(absoluteJump));
    std::memcpy(trampoline + stolen + sizeof(absoluteJump), &resume, sizeof(resume));
    if (!FlushInstructionCache(GetCurrentProcess(), relay, relaySize)) {
        return false;
    }

    DWORD protection = 0;
    if (!VirtualProtect(site, stolen, PAGE_EXECUTE_READWRITE, &protection)) {
        return false;
    }
    original = trampoline;
    const auto relative = static_cast<std::int32_t>(distance);
    unsigned char patch[]{0xE9, 0, 0, 0, 0, 0x90};
    static_assert(sizeof(patch) == stolen);
    std::memcpy(patch + 1, &relative, sizeof(relative));
    std::memcpy(site, patch, sizeof(patch));
    FlushInstructionCache(GetCurrentProcess(), site, stolen);
    DWORD previousProtection = 0;
    VirtualProtect(site, stolen, protection, &previousProtection);
    return true;
}

bool ReadGrid(const unsigned char* mesh, FieldGrid& grid)
{
    if (!mesh) {
        return false;
    }
    Point minimum{}, maximum{};
    std::memcpy(&minimum, mesh + meshBoundsMinOffset, sizeof(minimum));
    std::memcpy(&maximum, mesh + meshBoundsMaxOffset, sizeof(maximum));
    grid = {minimum.x, maximum.x, minimum.z, maximum.z};
    return custom_fields::ValidFieldGrid(grid);
}

bool ReadType(const unsigned char* type, const unsigned char* mesh, NativeFieldType& field)
{
    if (!type) {
        return false;
    }
    std::uint32_t category{};
    std::memcpy(&category, type + typeCategoryOffset, sizeof(category));
    if (category != fieldCategory) {
        return false;
    }
    if (!mesh) {
        std::memcpy(&mesh, type + typeMeshOffset, sizeof(mesh));
    }
    if (!ReadGrid(mesh, field.grid)) {
        return false;
    }
    SampleRange connections{};
    std::memcpy(&connections, type + typeConnectionsOffset, sizeof(connections));
    if (!connections.begin || connections.begin > connections.end || connections.end > connections.capacity ||
        (connections.end - connections.begin) % connectionSize != 0 ||
        (connections.end - connections.begin) / connectionSize > 1024) {
        return false;
    }
    std::size_t length = 0;
    const auto* asset = reinterpret_cast<const char*>(type);
    while (length < field.asset.size() && asset[length]) {
        ++length;
    }
    if (length == 0 || length == field.asset.size()) {
        return false;
    }
    field.asset.fill(0);
    std::memcpy(field.asset.data(), asset, length);
    for (auto address = connections.begin; address < connections.end; address += connectionSize) {
        const auto* connection = reinterpret_cast<const unsigned char*>(address);
        std::uint32_t kind{};
        std::memcpy(&kind, connection, sizeof(kind));
        if (kind != roadConnection) {
            continue;
        }
        std::memcpy(&field.entrance, connection + connectionEntranceOffset, sizeof(Point));
        std::memcpy(&field.inside, connection + connectionInsideOffset, sizeof(Point));
        const auto valid = [](const Point& point) {
            return std::abs(point.x) < 80000 && std::abs(point.y) < 10000 && std::abs(point.z) < 80000;
        };
        if (valid(field.entrance) && valid(field.inside) &&
            (field.entrance.x != field.inside.x || field.entrance.z != field.inside.z)) {
            field.edge = custom_fields::EntranceEdge(field.entrance, field.inside);
            return true;
        }
    }
    return false;
}

bool ReadFieldKey(const void* building, FieldKey& key)
{
    __try {
        if (!building) {
            return false;
        }
        const auto* bytes = static_cast<const unsigned char*>(building);
        const unsigned char* type = nullptr;
        const unsigned char* mesh = nullptr;
        std::memcpy(&type, bytes + fieldTypeOffset, sizeof(type));
        std::memcpy(&mesh, bytes + fieldMeshOffset, sizeof(mesh));
        NativeFieldType field{};
        if (!ReadType(type, mesh, field)) {
            return false;
        }
        float matrix[4][4]{};
        std::memcpy(matrix, bytes + fieldMatrixOffset, sizeof(matrix));
        key = {building, field, {matrix[3][0], matrix[3][1], matrix[3][2]}, matrix[0][0], matrix[0][2]};
        return std::isfinite(key.origin.x) && std::isfinite(key.origin.y) && std::isfinite(key.origin.z) &&
            std::abs(key.localXWorldX * key.localXWorldX + key.localXWorldZ * key.localXWorldZ - 1.0f) < 0.01f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SameField(const FieldKey& original, const FieldKey& current)
{
    return original.address == current.address && original.type.asset == current.type.asset &&
        original.origin.x == current.origin.x && original.origin.y == current.origin.y &&
        original.origin.z == current.origin.z && original.localXWorldX == current.localXWorldX &&
        original.localXWorldZ == current.localXWorldZ;
}

Point GetEntrance(const FieldKey& field)
{
    const auto& connection = field.type.entrance;
    return {field.origin.x + connection.x * field.localXWorldX - connection.z * field.localXWorldZ,
            field.origin.y + connection.y,
            field.origin.z + connection.x * field.localXWorldZ + connection.z * field.localXWorldX};
}

std::shared_ptr<const IndexedFieldSamples> IndexFieldSamples(const FieldKey& field, const FieldGrid& grid);

void RememberBoundary(const FieldKey& field, const DrawnFieldPlacement& placement)
{
    PlacedBoundary record{field, {}, placement.boundary.size(), placement.grid,
                          IndexFieldSamples(field, placement.grid)};
    std::memcpy(record.points.data(), placement.boundary.data(), placement.boundary.size_bytes());
    try {
        std::lock_guard lock(placedBoundariesMutex);
        placedBoundaries.push_back(record);
    } catch (const std::bad_alloc&) {
        host->log("custom-fields-draw could not keep the boundary for terrain updates");
    }
}

bool FindBoundary(const FieldKey& field, PlacedBoundary& output)
{
    const std::lock_guard lock(placedBoundariesMutex);
    for (const auto& record : placedBoundaries) {
        if (SameField(record.field, field)) {
            output = record;
            return true;
        }
    }
    return false;
}

void ClearFieldBoundaries()
{
    ResetFieldDrawing();
    const std::lock_guard lock(placedBoundariesMutex);
    placedBoundaries.clear();
}

bool ReadFieldList(const void* world, const void* const*& first, std::size_t& count)
{
    constexpr std::size_t listOffset = 0x11CD8;
    __try {
        std::uintptr_t range[2]{};
        std::memcpy(range, static_cast<const unsigned char*>(world) + listOffset, sizeof(range));
        if (range[1] < range[0] || (range[1] - range[0]) % sizeof(void*) ||
            (range[1] - range[0]) / sizeof(void*) > 262144) {
            return false;
        }
        first = reinterpret_cast<const void* const*>(range[0]);
        count = (range[1] - range[0]) / sizeof(void*);
        return first || !count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadFieldSlot(const void* const* list, std::size_t index, FieldKey& key)
{
    __try {
        return ReadFieldKey(list[index], key);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CopyFieldList(const void* const* first, std::span<const void*> output)
{
    __try {
        if (!output.empty()) {
            std::memcpy(output.data(), first, output.size_bytes());
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool FieldPresent(const void* world, const void* target, bool& found)
{
    const void* const* first = nullptr;
    std::size_t count = 0;
    if (!target || !ReadFieldList(world, first, count)) {
        return false;
    }
    __try {
        found = false;
        for (std::size_t index = 0; index < count; ++index) {
            if (first[index] == target) {
                found = true;
                break;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadObstructionBounds(const void* building, FieldGrid& bounds)
{
    __try {
        if (!building) {
            return false;
        }
        const auto* bytes = static_cast<const unsigned char*>(building);
        const unsigned char* mesh = nullptr;
        std::memcpy(&mesh, bytes + fieldMeshOffset, sizeof(mesh));
        if (!mesh) {
            return false;
        }
        float minimum[3]{}, maximum[3]{}, matrix[4][4]{};
        std::memcpy(minimum, mesh + meshBoundsMinOffset, sizeof(minimum));
        std::memcpy(maximum, mesh + meshBoundsMaxOffset, sizeof(maximum));
        std::memcpy(matrix, bytes + fieldMatrixOffset, sizeof(matrix));
        bounds = {matrix[3][0], matrix[3][0], matrix[3][2], matrix[3][2]};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const auto lowX = minimum[axis] * matrix[axis][0];
            const auto highX = maximum[axis] * matrix[axis][0];
            const auto lowZ = minimum[axis] * matrix[axis][2];
            const auto highZ = maximum[axis] * matrix[axis][2];
            if (!std::isfinite(lowX) || !std::isfinite(highX) || !std::isfinite(lowZ) ||
                !std::isfinite(highZ) || minimum[axis] > maximum[axis]) {
                return false;
            }
            bounds.minX += std::min(lowX, highX);
            bounds.maxX += std::max(lowX, highX);
            bounds.minZ += std::min(lowZ, highZ);
            bounds.maxZ += std::max(lowZ, highZ);
        }
        return std::abs(bounds.minX) < 80000 && std::abs(bounds.maxX) < 80000 &&
            std::abs(bounds.minZ) < 80000 && std::abs(bounds.maxZ) < 80000;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void QueueObstructedFields(void* world, const void* building, FieldGrid bounds)
{
    // The game checks obstruction clearance up to 10 m from each cell center.
    constexpr float clearance = 10.0f;
    bounds = {bounds.minX - clearance, bounds.maxX + clearance,
              bounds.minZ - clearance, bounds.maxZ + clearance};
    using QueueFieldUpdate = void (*)(void*, const void*);
    const auto queue = reinterpret_cast<QueueFieldUpdate>(host->exeBase + queueFieldUpdateRva);
    std::size_t affected = 0;
    {
        const std::lock_guard lock(placedBoundariesMutex);
        for (const auto& record : placedBoundaries) {
            const auto* address = record.field.address;
            if (address == building ||
                GridCellCount(record.grid) <= GridCellCount(record.field.type.grid) ||
                !custom_fields::BoundaryOverlaps(std::span(record.points).first(record.count), bounds)) {
                continue;
            }
            bool present = false;
            FieldKey live{};
            if (FieldPresent(world, address, present) && present && ReadFieldKey(address, live) &&
                SameField(record.field, live)) {
                queue(world, address);
                ++affected;
            }
        }
    }
    if (affected) {
        host->log("custom-fields-draw building placement requested updates for %zu expanded fields", affected);
    }
}

void ObserveBuildingCommit(void* world, void* building)
{
    using BuildingCommit = void (*)(void*, void*);
    reinterpret_cast<BuildingCommit>(host->exeBase + buildingCommitRva)(world, building);
    FieldGrid bounds{};
    if (world == host->exeBase + worldRva && ReadObstructionBounds(building, bounds)) {
        QueueObstructedFields(world, building, bounds);
    }
}

bool InvokeFieldRemoval(void* world, void* field)
{
    __try {
        removeNativeField(world, field, true, true, false, false, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::vector<custom_fields::SavedBoundary> CollectSavedFields(const void* world)
{
    const void* const* first = nullptr;
    std::size_t count = 0;
    if (!ReadFieldList(world, first, count)) {
        throw std::runtime_error("field list unavailable");
    }
    std::vector<custom_fields::SavedBoundary> result;
    const std::lock_guard lock(placedBoundariesMutex);
    if (placedBoundaries.empty()) {
        return result;
    }
    for (std::size_t slot = 0; slot < count; ++slot) {
        FieldKey live{};
        if (!ReadFieldSlot(first, slot, live)) {
            continue;
        }
        for (const auto& record : placedBoundaries) {
            if (SameField(record.field, live)) {
                result.push_back({static_cast<std::uint32_t>(slot), live.type.asset.data(), live.origin,
                                  live.localXWorldX, live.localXWorldZ, record.grid,
                                  {record.points.begin(), record.points.begin() + record.count}});
                break;
            }
        }
    }
    return result;
}

std::size_t RestoreSavedFields(const void* world, std::span<const custom_fields::SavedBoundary> records)
{
    const void* const* first = nullptr;
    std::size_t count = 0;
    if (!ReadFieldList(world, first, count)) {
        return 0;
    }
    std::vector<PlacedBoundary> restored;
    for (const auto& record : records) {
        const auto matches = [&record](const FieldKey& field) {
            return record.asset == field.type.asset.data() &&
                custom_fields::IsExpandedGrid(record.grid, field.type.grid, field.type.edge) &&
                std::abs(field.origin.x - record.origin.x) < 0.02f &&
                std::abs(field.origin.y - record.origin.y) < 0.02f &&
                std::abs(field.origin.z - record.origin.z) < 0.02f &&
                std::abs(field.localXWorldX - record.axisX) < 0.001f &&
                std::abs(field.localXWorldZ - record.axisZ) < 0.001f;
        };
        FieldKey verified{};
        if (record.slot < count && ReadFieldSlot(first, record.slot, verified) && matches(verified)) {
            // The slot and transform still identify the same field.
        } else {
            verified = {};
            for (std::size_t slot = 0; slot < count; ++slot) {
                FieldKey candidate{};
                if (!ReadFieldSlot(first, slot, candidate) || !matches(candidate)) {
                    continue;
                }
                if (verified.address) {
                    verified = {};
                    break;
                }
                verified = candidate;
            }
        }
        if (verified.address && std::none_of(restored.begin(), restored.end(), [&verified](const auto& entry) {
                return entry.field.address == verified.address;
            })) {
            PlacedBoundary boundary{verified, {}, record.points.size(), record.grid,
                                    IndexFieldSamples(verified, record.grid)};
            std::memcpy(boundary.points.data(), record.points.data(), record.points.size() * sizeof(Point));
            restored.push_back(boundary);
        }
    }
    const std::lock_guard lock(placedBoundariesMutex);
    placedBoundaries = std::move(restored);
    return placedBoundaries.size();
}

bool ReadTestCenter(Point& center)
{
    char value[96]{};
    const auto size = GetEnvironmentVariableA("CUSTOM_FIELDS_TEST_CENTER", value, sizeof(value));
    if (size == 0) {
        return false;
    }

    if (size < sizeof(value)) {
        auto* next = static_cast<const char*>(value);
        const auto* end = next + size;
        const auto x = std::from_chars(next, end, center.x);
        if (x.ec == std::errc{} && x.ptr < end && *x.ptr == ',') {
            const auto y = std::from_chars(x.ptr + 1, end, center.y);
            if (y.ec == std::errc{} && y.ptr < end && *y.ptr == ',') {
                const auto z = std::from_chars(y.ptr + 1, end, center.z);
                if (z.ec == std::errc{} && z.ptr == end &&
                    std::isfinite(center.x) && std::isfinite(center.y) && std::isfinite(center.z)) {
                    return true;
                }
            }
        }
    }
    host->log("custom-fields-probe invalid CUSTOM_FIELDS_TEST_CENTER. Use x,y,z in metres.");
    return false;
}

bool MatchesInstalledBuild(const TsmHost& candidate)
{
    if (!candidate.exeBase || candidate.exeSize != imageSize) {
        return false;
    }

    IMAGE_DOS_HEADER dos{};
    std::memcpy(&dos, candidate.exeBase, sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < static_cast<LONG>(sizeof(dos)) ||
        static_cast<std::size_t>(dos.e_lfanew) > candidate.exeSize - sizeof(IMAGE_NT_HEADERS64)) {
        return false;
    }

    IMAGE_NT_HEADERS64 pe{};
    std::memcpy(&pe, candidate.exeBase + dos.e_lfanew, sizeof(pe));
    return pe.Signature == IMAGE_NT_SIGNATURE &&
        pe.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
        pe.FileHeader.TimeDateStamp == imageTimestamp &&
        pe.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        pe.OptionalHeader.SizeOfImage == imageSize;
}

bool ReadRange(const unsigned char* building, std::size_t offset, std::size_t limit, SampleRange& range)
{
    std::memcpy(&range, building + offset, sizeof(range));
    return range.begin <= range.end && range.end <= range.capacity &&
        range.begin % alignof(Point) == 0 &&
        (range.end - range.begin) % sizeof(Point) == 0 &&
        (range.end - range.begin) / sizeof(Point) <= limit &&
        (range.begin != 0 || range.end == 0);
}

template <typename Value>
Value ReadNative(const void* object, std::size_t offset)
{
    Value value{};
    std::memcpy(&value, static_cast<const unsigned char*>(object) + offset, sizeof(value));
    return value;
}

template <typename Entry>
bool ReadNativeVector(const void* object, std::size_t offset, std::span<Entry>& entries)
{
    const auto range = ReadNative<SampleRange>(object, offset);
    if (range.begin > range.end || range.end > range.capacity || range.begin % alignof(Entry) ||
        (!range.begin && range.end) || (range.end - range.begin) % sizeof(Entry) ||
        (range.end - range.begin) / sizeof(Entry) > 65536) {
        return false;
    }
    entries = {reinterpret_cast<Entry*>(range.begin), (range.end - range.begin) / sizeof(Entry)};
    return true;
}

std::size_t MachineLimit(const void* field)
{
    // The field panel divides the native area by 100 to show hectares.
    return field ? custom_fields::FieldMachineLimit(ReadNative<float>(field, fieldAreaOffset) / 100.0,
                                                     hectaresPerMachine, maximumMachines) : 0;
}

struct NativeSkill {
    int kind;
    float rate;
    std::uint64_t data;
};
static_assert(sizeof(NativeSkill) == 16);

float GetVehicleSkill(const void* vehicle, int skill)
{
    const auto* type = ReadNative<const void*>(vehicle, vehicleTypeOffset);
    std::span<const NativeSkill> skills;
    if (!type || !ReadNativeVector(type, vehicleSkillsOffset, skills)) {
        return 0;
    }
    const auto entry = std::ranges::find(skills, skill, &NativeSkill::kind);
    return entry != skills.end() && std::isfinite(entry->rate) && entry->rate > 0 ? entry->rate : 0;
}

float AssignedMachineRate(const void* vehicle, int skill)
{
    if (!vehicle) {
        return 0;
    }
    const auto mode = ReadNative<int>(vehicle, vehicleModeOffset);
    const auto workMode = skill == sowingSkill ? sowingMode : harvestingMode;
    return mode == workMode ? GetVehicleSkill(vehicle, skill) : 0;
}

bool HasFinishedMachineRoute(const void* vehicle)
{
    std::span<const Point> path;
    const auto current = ReadNative<int>(vehicle, vehiclePathIndexOffset);
    return current >= 0 && ReadNativeVector(vehicle, vehiclePathOffset, path) &&
        static_cast<std::size_t>(current) >= path.size();
}

float WorkProgress(const void* field, int skill)
{
    const auto machine = skill == sowingSkill ? machineSowingOffset : machineHarvestOffset;
    const auto manual = skill == sowingSkill ? manualSowingOffset : manualHarvestOffset;
    return std::clamp(ReadNative<float>(field, machine) + ReadNative<float>(field, manual), 0.0f, 1.0f);
}

void ObserveFieldWork(void* world, const void* field, float elapsed)
{
    using FieldTick = void (*)(void*, const void*, float);
    const auto tick = reinterpret_cast<FieldTick>(host->exeBase + fieldTickRva);
    constexpr ULONGLONG reportInterval = 5000;
    static thread_local ULONGLONG nextReport = 0;
    const auto now = GetTickCount64();
    std::span<const void* const> machines;
    if (now < nextReport || elapsed <= 0 || !field || MachineLimit(field) <= 1 ||
        !ReadNativeVector(field, vehiclesAtBuildingOffset, machines) || machines.empty()) {
        tick(world, field, elapsed);
        return;
    }

    const auto area = ReadNative<float>(field, fieldAreaOffset) / 100.0;
    const auto present = machines.size();
    const auto limit = MachineLimit(field);
    const float before[]{WorkProgress(field, harvestSkill), WorkProgress(field, sowingSkill)};
    MachineWorkReport report[2]{};
    auto* const previous = currentWorkReport;
    currentWorkReport = report;
    __try {
        tick(world, field, elapsed);
    } __finally {
        currentWorkReport = previous;
    }
    nextReport = now + reportInterval;
    for (const int skill : {sowingSkill, harvestSkill}) {
        const auto& work = report[skill];
        if (work.combinedRate > 0) {
            host->log("custom-fields-work %s: %.2f ha, %zu at field, %zu contributing, limit %zu, "
                      "rate %.6f -> %.6f, progress %.4f%% -> %.4f%%",
                      skill == sowingSkill ? "sowing" : "harvesting", area, present, work.working, limit,
                      work.originalRate, work.combinedRate, 100.0 * before[skill],
                      100.0 * WorkProgress(field, skill));
        }
    }
    if (report[sowingSkill].combinedRate <= 0 && report[harvestSkill].combinedRate <= 0) {
        host->log("custom-fields-work waiting: %.2f ha, %zu at field, no machine work this update",
                  area, present);
    }
}

bool ReadSavedGrid(const unsigned char* building, const FieldKey& field, FieldGrid& grid)
{
    __try {
        SampleRange range{};
        if (!ReadRange(building, fieldSamplesOffset, custom_fields::maxFieldCells, range) ||
            range.begin == range.end) {
            return false;
        }

        Point minimum{}, maximum{};
        for (auto address = range.begin; address < range.end; address += sizeof(Point)) {
            Point cell{};
            std::memcpy(&cell, reinterpret_cast<const void*>(address), sizeof(cell));
            const auto dx = cell.x - field.origin.x;
            const auto dz = cell.z - field.origin.z;
            const auto x = dx * field.localXWorldX + dz * field.localXWorldZ;
            const auto z = dz * field.localXWorldX - dx * field.localXWorldZ;
            if (!(std::abs(x) < 80000 && std::abs(z) < 80000)) {
                return false;
            }
            minimum.x = std::min(minimum.x, x);
            minimum.z = std::min(minimum.z, z);
            maximum.x = std::max(maximum.x, x);
            maximum.z = std::max(maximum.z, z);
        }
        const Point extents[]{minimum, maximum};
        grid = custom_fields::ExpandGrid(field.type.grid, extents, field.type.edge);
        return custom_fields::ValidFieldGrid(grid) &&
            custom_fields::GridCellCount(grid) > custom_fields::GridCellCount(field.type.grid);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadFieldSamples(const void* building, FieldSampleSummary& summary)
{
    __try {
        if (!building) {
            return false;
        }

        const auto* bytes = static_cast<const unsigned char*>(building);
        const unsigned char* type = nullptr;
        std::memcpy(&type, bytes + fieldTypeOffset, sizeof(type));
        if (!type) {
            return false;
        }
        std::uint32_t category = 0;
        std::memcpy(&category, type + typeCategoryOffset, sizeof(category));
        if (category != fieldCategory) {
            return false;
        }

        SampleRange range{};
        if (!ReadRange(bytes, fieldSamplesOffset, maxSamples, range)) {
            return false;
        }

        summary.count = (range.end - range.begin) / sizeof(Point);
        for (auto address = range.begin; address < range.end; address += sizeof(Point)) {
            Point point{};
            std::memcpy(&point, reinterpret_cast<const void*>(address), sizeof(point));
            if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
                return false;
            }
            if (address == range.begin) {
                summary.min = point;
                summary.max = point;
            } else {
                summary.min = {fminf(summary.min.x, point.x), fminf(summary.min.y, point.y),
                               fminf(summary.min.z, point.z)};
                summary.max = {fmaxf(summary.max.x, point.x), fmaxf(summary.max.y, point.y),
                               fmaxf(summary.max.z, point.z)};
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadCornerCut(const unsigned char* building, CornerCut& cut)
{
    const unsigned char* type = nullptr;
    std::memcpy(&type, building + fieldTypeOffset, sizeof(type));
    if (!type || std::memcmp(type, "field_medium", sizeof("field_medium")) != 0) {
        return false;
    }
    std::uint32_t category = 0;
    std::memcpy(&category, type + typeCategoryOffset, sizeof(category));
    if (category != fieldCategory) {
        return false;
    }

    float matrix[4][4]{};
    std::memcpy(matrix, building + fieldMatrixOffset, sizeof(matrix));
    // C3D transforms row vectors. The field has a horizontal rotation.
    const auto xx = matrix[0][0];
    const auto xz = matrix[0][2];
    const auto zx = matrix[2][0];
    const auto zz = matrix[2][2];
    if (!(std::fabs(xx * xx + xz * xz - 1.0f) < 0.01f &&
          std::fabs(zx * zx + zz * zz - 1.0f) < 0.01f &&
          std::fabs(xx * zx + xz * zz) < 0.01f)) {
        return false;
    }

    const unsigned char* mesh = nullptr;
    std::memcpy(&mesh, building + fieldMeshOffset, sizeof(mesh));
    if (!mesh) {
        return false;
    }
    Point min{}, max{};
    std::memcpy(&min, mesh + meshBoundsMinOffset, sizeof(min));
    std::memcpy(&max, mesh + meshBoundsMaxOffset, sizeof(max));
    const auto width = max.x - min.x;
    const auto length = max.z - min.z;
    if (!(width > 140.0f && width < 180.0f && length > 80.0f && length < 110.0f)) {
        return false;
    }

    const Point origin{matrix[3][0], matrix[3][1], matrix[3][2]};
    const auto cutX = min.x + width * 0.5f;
    const auto cutZ = min.z + length * 0.5f;
    const auto dx = origin.x + cutX * xx + cutZ * zx - testCenter.x;
    const auto dz = origin.z + cutX * xz + cutZ * zz - testCenter.z;
    if (!(dx * dx + dz * dz <= testRadius * testRadius &&
          std::fabs(origin.y - testCenter.y) <= testHeightTolerance)) {
        return false;
    }
    cut = {origin, xx, xz, zx, zz, cutX, cutZ};
    return true;
}

bool DetailGroupsMatch(std::span<const Point> cells, std::span<const Point> detail)
{
    if (detail.size() != cells.size() * detailPointsPerCell) {
        return false;
    }
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const auto& center = detail[i * detailPointsPerCell + detailPointsPerCell / 2];
        const auto dx = center.x - cells[i].x;
        const auto dz = center.z - cells[i].z;
        if (!(dx * dx + dz * dz < 25.0f)) {
            return false;
        }
    }
    return true;
}

bool CopySamples(SampleRange range, std::span<Point> output)
{
    __try {
        std::memcpy(output.data(), reinterpret_cast<const void*>(range.begin), output.size_bytes());
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadCollisionSamples(const void* building, SampleRange& samples)
{
    __try {
        return ReadRange(static_cast<const unsigned char*>(building), fieldSamplesOffset,
                         custom_fields::maxFieldCells, samples);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool BuildCollisionIndex(SampleRange range, custom_fields::FieldCollisionIndex& index)
{
    try {
        std::vector<Point> samples((range.end - range.begin) / sizeof(Point));
        return !samples.empty() && CopySamples(range, samples) && index.Build(std::move(samples));
    } catch (const std::bad_alloc&) {
        return false;
    }
}

std::shared_ptr<const IndexedFieldSamples> IndexFieldSamples(const FieldKey& field, const FieldGrid& grid)
{
    SampleRange range{};
    if (!originalFieldCollision || GridCellCount(grid) <= GridCellCount(field.type.grid) ||
        !ReadCollisionSamples(field.address, range) || range.begin == range.end) {
        return {};
    }
    try {
        auto indexed = std::make_shared<IndexedFieldSamples>();
        indexed->range = range;
        if (BuildCollisionIndex(range, indexed->index)) {
            return indexed;
        }
    } catch (const std::bad_alloc&) {
        // The game can still check its samples directly.
    }
    return {};
}

int ObserveFieldCollision(void* world, const void* field, const Point* point, const void* checkSamples, float radius)
{
    if (checkSamples && point && std::isfinite(point->x) && std::isfinite(point->z) &&
        std::isfinite(radius) && radius > 0) {
        std::shared_ptr<const IndexedFieldSamples> collision;
        {
            const std::lock_guard lock(placedBoundariesMutex);
            const auto record = std::ranges::find_if(placedBoundaries, [field](const PlacedBoundary& entry) {
                return entry.field.address == field && entry.collision;
            });
            SampleRange range{};
            if (record != placedBoundaries.end() && ReadCollisionSamples(field, range) &&
                range.begin == record->collision->range.begin && range.end == record->collision->range.end) {
                collision = record->collision;
            }
        }
        if (collision) {
            // A null fourth argument keeps the game's footprint check active and skips its sample scan.
            const int footprint = originalFieldCollision(world, field, point, nullptr, radius);
            if (footprint) {
                return footprint;
            }
            return collision->index.HasCellWithin(*point, radius, fieldDistance) ? 2 : 0;
        }
    }
    return originalFieldCollision(world, field, point, checkSamples, radius);
}

bool StartFieldCollisionIndex()
{
    const auto engine = GetModuleHandleW(L"C3DDLL64.dll");
    const auto distance = engine ? GetProcAddress(engine, "?C3DCalcDistance2d@@YAMAEBVC3DVECTOR3@@0@Z") : nullptr;
    const auto* image = host->exeBase;
    if (!distance || std::memcmp(image + fieldDistanceCallRva, fieldDistanceCall, sizeof(fieldDistanceCall)) != 0 ||
        std::memcmp(image + fieldDistanceImportRva, &distance, sizeof(distance)) != 0) {
        return false;
    }
    std::memcpy(&fieldDistance, &distance, sizeof(fieldDistance));
    return host->installInlineHook(host->exeBase + fieldCollisionRva, reinterpret_cast<void*>(ObserveFieldCollision),
                                   reinterpret_cast<void**>(&originalFieldCollision), fieldCollisionPrologue,
                                   sizeof(fieldCollisionPrologue), "Custom Fields collision index") != 0;
}

bool StartFieldNeighborScan()
{
    const auto* image = host->exeBase;
    if (!fieldDistance ||
        std::memcmp(image + neighborDistanceCallRva, neighborDistanceCall, sizeof(neighborDistanceCall)) != 0 ||
        std::memcmp(image + afterNeighborScanRva, afterNeighborScanInstructions,
                    sizeof(afterNeighborScanInstructions)) != 0) {
        return false;
    }
    fieldAfterNeighborScan = host->exeBase + afterNeighborScanRva;
    return host->installInlineHook(host->exeBase + neighborScanRva, reinterpret_cast<void*>(FieldNeighborScanThunk),
                                   &originalFieldNeighborScan, neighborScanInstructions,
                                   sizeof(neighborScanInstructions), "Custom Fields mesh neighbors") != 0;
}

bool StartFieldPrimaryNeighborScan()
{
    const auto* image = host->exeBase;
    if (!fieldDistance ||
        std::memcmp(image + primaryNeighborDistanceCallRva, primaryNeighborDistanceCall,
                    sizeof(primaryNeighborDistanceCall)) != 0 ||
        std::memcmp(image + afterPrimaryNeighborScanRva, afterPrimaryNeighborScanInstructions,
                    sizeof(afterPrimaryNeighborScanInstructions)) != 0) {
        return false;
    }
    fieldAfterPrimaryNeighborScan = host->exeBase + afterPrimaryNeighborScanRva;
    return host->installInlineHook(host->exeBase + primaryNeighborScanRva,
                                   reinterpret_cast<void*>(FieldPrimaryNeighborScanThunk),
                                   &originalFieldPrimaryNeighborScan, primaryNeighborScanInstructions,
                                   sizeof(primaryNeighborScanInstructions), "Custom Fields primary mesh neighbors") != 0;
}

bool StartFieldAcceptedCellHook()
{
    const auto* image = host->exeBase;
    if (std::memcmp(image + afterAcceptedCellRva, afterAcceptedCellInstructions,
                    sizeof(afterAcceptedCellInstructions)) != 0) {
        return false;
    }

    fieldAfterAcceptedCell = host->exeBase + afterAcceptedCellRva;
    fieldAcceptedCellContextSlot = host->exeBase + acceptedCellContextSlotRva;
    void* unusedTrampoline = nullptr;
    return host->installInlineHook(host->exeBase + acceptedCellRva,
                                   reinterpret_cast<void*>(FieldAcceptedCellThunk), &unusedTrampoline,
                                   acceptedCellInstructions, sizeof(acceptedCellInstructions),
                                   "Custom Fields skip outside cells") != 0;
}

bool StartFieldRemovalScan()
{
    const auto engine = GetModuleHandleW(L"C3DDLL64.dll");
    const auto equality = engine ? GetProcAddress(engine, "??8C3DVECTOR3@@QEBA_NAEBV0@@Z") : nullptr;
    const auto* image = host->exeBase;
    if (!equality ||
        std::memcmp(image + sampleEqualityCallRva, sampleEqualityCall, sizeof(sampleEqualityCall)) != 0 ||
        std::memcmp(image + sampleEqualityImportRva, &equality, sizeof(equality)) != 0 ||
        std::memcmp(reinterpret_cast<const void*>(equality), sampleEqualityInstructions,
                    sizeof(sampleEqualityInstructions)) != 0 ||
        std::memcmp(image + afterRemovalScanRva, afterRemovalScanInstructions,
                    sizeof(afterRemovalScanInstructions)) != 0) {
        return false;
    }

    fieldAfterRemovalScan = host->exeBase + afterRemovalScanRva;
    return host->installInlineHook(host->exeBase + removalScanRva, reinterpret_cast<void*>(FieldRemovalScanThunk),
                                   &originalFieldRemovalScan, removalScanInstructions,
                                   sizeof(removalScanInstructions), "Custom Fields removed cell scan") != 0;
}

bool ReadSampleRanges(const unsigned char* building, SampleRange& cells, SampleRange& detail)
{
    __try {
        return ReadRange(building, fieldSamplesOffset, custom_fields::maxFieldCells, cells) &&
            ReadRange(building, fieldDetailOffset, custom_fields::maxFieldCells * detailPointsPerCell, detail);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool BackupFieldSamples(const void* building, SampleBackup& backup)
{
    SampleRange cells{}, detail{};
    if (!ReadSampleRanges(static_cast<const unsigned char*>(building), cells, detail)) {
        return false;
    }
    const auto count = (cells.end - cells.begin) / sizeof(Point);
    if (!count || detail.end - detail.begin != count * detailPointsPerCell * sizeof(Point)) {
        return false;
    }
    try {
        backup.cells.resize(count);
        backup.detail.resize(count * detailPointsPerCell);
        return CopySamples(cells, backup.cells) && CopySamples(detail, backup.detail);
    } catch (const std::bad_alloc&) {
        return false;
    }
}

bool RestoreFieldSamples(const SampleBackup& backup, const SampleRange& cells, const SampleRange& detail)
{
    const auto cellBytes = backup.cells.size() * sizeof(Point);
    const auto detailBytes = backup.detail.size() * sizeof(Point);
    if (cells.capacity - cells.begin < cellBytes || detail.capacity - detail.begin < detailBytes) {
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(cells.begin), backup.cells.data(), cellBytes);
    std::memcpy(reinterpret_cast<void*>(detail.begin), backup.detail.data(), detailBytes);
    return true;
}

void ObserveRebuild(void* world, void* building, bool third, bool fourth, bool fifth)
{
    const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    const auto callerRva = caller - reinterpret_cast<std::uintptr_t>(host->exeBase);
    const char* cause = nullptr;
    switch (callerRva) {
        case placementReturnRva: cause = "placement"; break;
        case terrainUpdateReturnRva: cause = "update"; break;
        case loadReturnRva: cause = "load"; break;
        default: break;
    }
    if (callerRva == loadReturnRva) {
        ClearFieldBoundaries();
    }
    if (originalFieldCollision) {
        const std::lock_guard lock(placedBoundariesMutex);
        for (auto& record : placedBoundaries) {
            if (record.field.address == building) {
                record.collision.reset();
            }
        }
    }

    const auto priorClip = activeClip;
    auto* drawn = callerRva == placementReturnRva ? CurrentDrawnFieldPlacement() : nullptr;
    DrawnFieldPlacement update{};
    FieldKey key{};
    FieldGrid savedGrid{};
    const FieldGrid* bounds = nullptr;
    PlacedBoundary priorBoundary{};
    SampleBackup backup{};
    const SampleBackup* previousSamples = nullptr;
    bool keyValid = false;
    if (callerRva == placementReturnRva) {
        {
            const std::lock_guard lock(placedBoundariesMutex);
            std::erase_if(placedBoundaries, [building](const PlacedBoundary& record) {
                return record.field.address == building;
            });
        }
        if (drawn) {
            keyValid = ReadFieldKey(building, key);
        }
    } else if (callerRva == terrainUpdateReturnRva && ReadFieldKey(building, key) &&
               FindBoundary(key, priorBoundary)) {
        update = {std::span(priorBoundary.points).first(priorBoundary.count), GetEntrance(key), priorBoundary.grid};
        drawn = &update;
        if (BackupFieldSamples(building, backup)) {
            previousSamples = &backup;
        }
    } else if (extendedEnabled && callerRva == loadReturnRva && ReadFieldKey(building, key) &&
               ReadSavedGrid(static_cast<const unsigned char*>(building), key, savedGrid)) {
        bounds = &savedGrid;
    }
    if (drawn) {
        drawn->rebuilt = true;
        if (keyValid) {
            drawn->entrance = GetEntrance(key);
            drawn->createdField = building;
        }
        if (extendedEnabled && key.address &&
            custom_fields::IsExpandedGrid(drawn->grid, key.type.grid, key.type.edge) &&
            custom_fields::GridCellCount(drawn->grid) > custom_fields::GridCellCount(key.type.grid)) {
            bounds = &drawn->grid;
        }
    }
    activeClip = {bounds || (drawn && (keyValid || drawn == &update)) || (!drawn && clipEnabled && cause)
                      ? building : nullptr,
                  nullptr, 0, 0, drawn, bounds, key.address ? &key : nullptr, previousSamples, 0, 0};
    MeshNeighborScan meshNeighbors;
    if (bounds && (originalFieldPrimaryNeighborScan || originalFieldNeighborScan)) {
        activeClip.meshNeighbors = &meshNeighbors;
    }
    const bool timeUpdate = drawn == &update && bounds;
    const auto started = timeUpdate ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    originalRebuild(world, building, third, fourth, fifth);
    if (timeUpdate) {
        const auto finished = std::chrono::steady_clock::now();
        const auto scanned = activeClip.finishedCellScan == std::chrono::steady_clock::time_point{}
            ? finished : activeClip.finishedCellScan;
        const auto totalMs = std::chrono::duration_cast<std::chrono::milliseconds>(finished - started).count();
        const auto scanMs = std::chrono::duration_cast<std::chrono::milliseconds>(scanned - started).count();
        host->log("custom-fields-draw expanded field rebuild took %lld ms (%lld ms before clipping, "
                  "%zu cells skipped outside the outline, %zu indexed mesh neighbor scans)%s",
                  totalMs, scanMs, activeClip.skippedOutsideCells, meshNeighbors.indexedScans,
                  activeClip.compactedRemovedCells ? " with fast removed-cell scan" : "");
    }
    const auto result = activeClip;
    activeClip = priorClip;
    if (!cause) {
        return;
    }
    if (keyValid && drawn && drawn->applied) {
        RememberBoundary(key, *drawn);
    } else if (originalFieldCollision && drawn == &update) {
        auto collision = IndexFieldSamples(key, priorBoundary.grid);
        const std::lock_guard lock(placedBoundariesMutex);
        for (auto& record : placedBoundaries) {
            if (SameField(record.field, key)) {
                record.collision = std::move(collision);
                break;
            }
        }
    }
    if (bounds) {
        host->log("custom-fields-draw %s expanded grid %d x %d", cause, bounds->Columns(), bounds->Rows());
    }
    if (result.emptyColumns) {
        host->log("custom-fields-draw %s checked past %zu empty columns", cause, result.emptyColumns);
    }
    if (result.preliminaryStops) {
        host->log("custom-fields-draw %s scanned %zu columns that the preliminary check rejected",
                  cause, result.preliminaryStops);
    }
    if (drawn && result.status) {
        host->log("custom-fields-draw %s boundary %s (%zu -> %zu cells)",
                  cause, result.status, result.before, result.after);
    } else if (drawn) {
        host->log("custom-fields-draw %s boundary could not reach the native sample filter", cause);
    }

    // The game can rebuild its placement preview each frame.
    if (callerRva == placementReturnRva) {
        static thread_local ULONGLONG nextPlacementLog = 0;
        const auto now = GetTickCount64();
        if (now < nextPlacementLog) {
            return;
        }
        nextPlacementLog = now + 250;
    }

    if (!drawn && result.status) {
        host->log("custom-fields-probe %s L-shape: %s (%zu -> %zu cells)",
                  cause, result.status, result.before, result.after);
    }

    FieldSampleSummary summary{};
    if (!ReadFieldSamples(building, summary)) {
        host->log("custom-fields-probe %s: field sample data is not valid", cause);
        return;
    }
    host->log("custom-fields-probe %s: samples=%zu min=(%.2f,%.2f,%.2f) max=(%.2f,%.2f,%.2f)",
              cause, summary.count, summary.min.x, summary.min.y, summary.min.z,
              summary.max.x, summary.max.y, summary.max.z);
}

} // namespace

extern "C" int CheckFieldDispatch(const void* farm, const void* field, int skill, const void* candidate)
{
    if (!fieldMachinesEnabled || (skill != sowingSkill && skill != harvestSkill)) {
        return -1;
    }
    __try {
        const auto limit = MachineLimit(field);
        std::span<const void* const> resident, fleet;
        if (!limit || !ReadNativeVector(field, vehiclesAtBuildingOffset, resident) ||
            !ReadNativeVector(farm, vehiclesAtBuildingOffset, fleet)) {
            return -1;
        }
        std::size_t machines = 0;
        for (const auto* vehicle : resident) {
            if (vehicle != candidate && AssignedMachineRate(vehicle, skill) > 0 && ++machines >= limit) {
                return 0;
            }
        }
        for (const auto* vehicle : fleet) {
            if (!vehicle || vehicle == candidate || AssignedMachineRate(vehicle, skill) <= 0 ||
                std::ranges::find(resident, vehicle) != resident.end()) {
                continue;
            }
            // The game stores the destination of the current trip separately from the route list.
            auto* target = ReadNative<const void*>(vehicle, vehicleTargetBuildingOffset);
            if (!target) {
                std::span<const void* const> destinations;
                if (!ReadNativeVector(vehicle, vehicleDestinationsOffset, destinations)) {
                    return -1;
                }
                // A new farm trip can have a route before the game sets its destination index.
                const auto index = static_cast<std::size_t>(
                    std::max(0, ReadNative<int>(vehicle, vehicleDestinationIndexOffset)));
                if (index < destinations.size()) {
                    target = destinations[index];
                }
            }
            if (target == field && ++machines >= limit) {
                return 0;
            }
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

extern "C" float GetFieldMachineRate(const void* field, float nativeRate, int skill)
{
    if (!fieldMachinesEnabled) {
        return nativeRate;
    }
    __try {
        const auto limit = MachineLimit(field);
        std::span<const void* const> machines;
        if (limit <= 1 || !ReadNativeVector(field, vehiclesAtBuildingOffset, machines) || machines.empty()) {
            return nativeRate;
        }
        const auto area = ReadNative<float>(field, fieldAreaOffset);
        if (!std::isfinite(area) || area <= 0) {
            return nativeRate;
        }
        using VehicleUnavailable = bool (*)(const void*);
        const auto unavailable = reinterpret_cast<VehicleUnavailable>(host->exeBase + vehicleUnavailableRva);
        const auto factor = skill == sowingSkill ? ReadNative<float>(host->exeBase, sowingScaleRva) : 1.0f;
        auto rate = nativeRate;
        std::size_t working = nativeRate > 0 ? 1 : 0;
        for (const auto* vehicle : machines.subspan(1)) {
            const auto machineRate = AssignedMachineRate(vehicle, skill);
            if (machineRate <= 0 || !HasFinishedMachineRoute(vehicle) ||
                unavailable(vehicle)) {
                continue;
            }
            rate += machineRate / area * factor;
            if (++working == limit) {
                break;
            }
        }
        if (currentWorkReport) {
            currentWorkReport[skill] = {working, nativeRate, rate};
        }
        return rate;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nativeRate;
    }
}

bool ReadNativeFieldType(const void* type, NativeFieldType& field)
{
    __try {
        return ReadType(static_cast<const unsigned char*>(type), nullptr, field);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CaptureNativeFields(const void* world, std::vector<const void*>& entries)
{
    const void* const* first = nullptr;
    std::size_t count = 0;
    if (!removeNativeField || !ReadFieldList(world, first, count)) {
        return false;
    }
    try {
        entries.resize(count);
        return CopyFieldList(first, entries);
    } catch (const std::bad_alloc&) {
        return false;
    }
}

bool RemoveRejectedField(void* world, void* field, std::span<const void* const> previousFields)
{
    bool present = false;
    FieldKey verified{};
    if (!removeNativeField || !field ||
        std::find(previousFields.begin(), previousFields.end(), field) != previousFields.end() ||
        !FieldPresent(world, field, present) || !present || !ReadFieldKey(field, verified) ||
        !InvokeFieldRemoval(world, field)) {
        return false;
    }
    return FieldPresent(world, field, present) && !present;
}

extern "C" void ApplyFieldBounds(void* building, Point* bounds)
{
    if (building && building == activeClip.building && activeClip.grid) {
        const auto& grid = *activeClip.grid;
        bounds[0].x = grid.minX;
        bounds[0].z = grid.minZ;
        bounds[1].x = grid.maxX;
        bounds[1].z = grid.maxZ;
    }
}

extern "C" bool ContinueFieldScan(const void* building)
{
    return fullScanEnabled && building && building == activeClip.building && activeClip.drawn;
}

extern "C" Point* CompactRemovedFieldCells(const void* building, Point* oldBegin, Point* oldEnd)
{
    if (!building || building != activeClip.building || !activeClip.grid || !activeClip.backup) {
        return nullptr;
    }
    const auto begin = reinterpret_cast<std::uintptr_t>(oldBegin);
    const auto end = reinterpret_cast<std::uintptr_t>(oldEnd);
    if (!begin || end <= begin || begin % alignof(Point) || (end - begin) % sizeof(Point) ||
        (end - begin) / sizeof(Point) > custom_fields::maxFieldCells) {
        return nullptr;
    }
    SampleRange range{};
    if (!ReadCollisionSamples(building, range)) {
        return nullptr;
    }
    try {
        std::vector<Point> current((range.end - range.begin) / sizeof(Point));
        if (current.empty() || !CopySamples(range, current)) {
            return nullptr;
        }
        const auto kept = custom_fields::KeepRemovedFieldCells({oldBegin, oldEnd}, current);
        if (kept) {
            activeClip.compactedRemovedCells = true;
            return oldBegin + *kept;
        }
    } catch (const std::bad_alloc&) {
        // The game can still compare the two lists directly.
    }
    return nullptr;
}

extern "C" bool CheckFieldMeshNeighbors(const void* building, const Point* positions,
                                        float radius, unsigned char* flags)
{
    auto* scan = activeClip.meshNeighbors;
    if (!scan || !building || building != activeClip.building || !std::isfinite(radius) || radius <= 0) {
        return false;
    }
    if (!scan->attempted) {
        scan->attempted = true;
        SampleRange range{};
        scan->ready = ReadCollisionSamples(building, range) && BuildCollisionIndex(range, scan->index);
    }
    if (!scan->ready) {
        return false;
    }
    for (std::size_t i = 0; i < 8; ++i) {
        if (flags[i] != 1 && std::isfinite(positions[i].x) && std::isfinite(positions[i].z) &&
            scan->index.HasCellWithin(positions[i], radius, fieldDistance)) {
            flags[i] = 1;
        }
    }
    ++scan->indexedScans;
    return true;
}

extern "C" bool SkipOutsideFieldBoundary(const void* building, const Point* center)
{
    const auto* drawn = activeClip.drawn;
    if (!building || building != activeClip.building || !activeClip.grid || !activeClip.backup || !drawn ||
        !std::isfinite(center->x) || !std::isfinite(center->z) ||
        custom_fields::BoundaryContains(drawn->boundary, *center)) {
        return false;
    }
    ++activeClip.skippedOutsideCells;
    return true;
}

extern "C" bool ContinueFieldAfterPrecheck(const void* building)
{
    if (!ContinueFieldScan(building)) {
        return false;
    }
    ++activeClip.preliminaryStops;
    return true;
}

extern "C" int GetFieldStartRow(const void* building, const unsigned char* frame)
{
    if (!ContinueFieldScan(building)) {
        return -1;
    }

    // Alternate direction at each column. Start at its edge even if the
    // game's preliminary search found an open cell farther in.
    int rows = 0;
    int column = 0;
    std::memcpy(&rows, frame - 0x24, sizeof(rows));
    std::memcpy(&column, frame + 0x18, sizeof(column));
    return (column & 1) != 0 ? rows - 1 : 0;
}

extern "C" void KeepFieldColumnScan(const void* building, unsigned char* frame)
{
    if (ContinueFieldScan(building)) {
        // The native loop still stops at the last column.
        if (!frame[-0x50]) {
            ++activeClip.emptyColumns;
        }
        frame[-0x50] = 1;
    }
}

extern "C" void ApplyFieldShape(void* building)
{
    if (!building || building != activeClip.building) {
        return;
    }
    if (activeClip.grid) {
        activeClip.finishedCellScan = std::chrono::steady_clock::now();
    }

    __try {
        auto* bytes = static_cast<unsigned char*>(building);
        CornerCut cut{};
        if (!activeClip.drawn && !ReadCornerCut(bytes, cut)) {
            return;
        }

        SampleRange cellRange{}, detailRange{};
        if (!ReadRange(bytes, fieldSamplesOffset, maxSamples, cellRange) ||
            !ReadRange(bytes, fieldDetailOffset, maxSamples * detailPointsPerCell, detailRange)) {
            activeClip.status = "invalid sample range";
            if (activeClip.drawn) {
                activeClip.drawn->issue = L"The game returned unusable field data. Choose another location.";
            }
            return;
        }
        const std::span cells(reinterpret_cast<Point*>(cellRange.begin),
                              (cellRange.end - cellRange.begin) / sizeof(Point));
        const std::span detail(reinterpret_cast<Point*>(detailRange.begin),
                               (detailRange.end - detailRange.begin) / sizeof(Point));
        activeClip.before = cells.size();
        activeClip.after = cells.size();
        const auto groupsMatch = DetailGroupsMatch(cells, detail);
        if (!groupsMatch && !activeClip.backup) {
            activeClip.status = "detail groups did not match";
            if (activeClip.drawn) {
                activeClip.drawn->issue = L"The game returned unusable field data. Choose another location.";
            }
            return;
        }
        std::size_t kept = 0;
        bool applied = true;
        if (auto* drawn = activeClip.drawn) {
            const auto mode = drawn->createdField ? custom_fields::BoundaryMode::placement
                                                  : custom_fields::BoundaryMode::update;
            const auto result = groupsMatch ? custom_fields::ClipBoundary(cells, detail, drawn->boundary,
                                                                           drawn->entrance, mode)
                                            : custom_fields::BoundaryClip{custom_fields::BoundaryResult::invalid, 0};
            if (result.result != custom_fields::BoundaryResult::valid) {
                activeClip.status = result.result == custom_fields::BoundaryResult::noEntrance
                    ? "does not reach the entrance"
                    : result.result == custom_fields::BoundaryResult::disconnected
                        ? "contains disconnected cells" : "contains too few usable cells";
                drawn->issue = result.result == custom_fields::BoundaryResult::noEntrance
                    ? L"Obstacles block access to the field. Extend the outline toward the entrance."
                    : result.result == custom_fields::BoundaryResult::disconnected
                        ? L"Obstacles split the field. Draw one connected area."
                        : L"Too few usable cells. Move the outline away from the obstruction.";
                if (activeClip.backup && RestoreFieldSamples(*activeClip.backup, cellRange, detailRange)) {
                    kept = activeClip.backup->cells.size();
                    activeClip.status = "kept the previous cells because no usable update was available";
                    NotifyFieldDrawing(L"No usable cells remain after the change. The field kept its previous shape.");
                } else if (activeClip.grid && activeClip.field && groupsMatch) {
                    // Bound a failed provisional placement until it can be removed.
                    const auto& field = *activeClip.field;
                    kept = custom_fields::ClipToGrid(cells, detail, field.origin, field.localXWorldX,
                                                      field.localXWorldZ, field.type.grid);
                } else {
                    return;
                }
                applied = false;
            } else {
                kept = result.kept;
            }
        } else {
            kept = custom_fields::ClipCorner(cells, detail, cut);
            if (kept == cells.size()) {
                activeClip.status = "no cells clipped";
                return;
            }
        }

        cellRange.end = cellRange.begin + kept * sizeof(Point);
        detailRange.end = detailRange.begin + kept * detailPointsPerCell * sizeof(Point);
        std::memcpy(bytes + fieldSamplesOffset + offsetof(SampleRange, end), &cellRange.end, sizeof(cellRange.end));
        std::memcpy(bytes + fieldDetailOffset + offsetof(SampleRange, end), &detailRange.end, sizeof(detailRange.end));
        if (auto* drawn = activeClip.drawn; drawn && applied) {
            drawn->applied = true;
            drawn->kept = kept;
        }
        activeClip.after = kept;
        if (applied) {
            activeClip.status = "applied";
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        activeClip.status = "sample access failed";
    }
}

extern "C" __declspec(dllexport) unsigned TsmPluginApiVersion()
{
    return TSM_API_VERSION;
}

extern "C" __declspec(dllexport) int TsmPluginInit(const TsmHost* candidate, TsmPluginInfo* info)
{
    constexpr auto requiredHostSize = offsetof(TsmHost, installInlineHook) + sizeof(TsmHost::installInlineHook);
    if (!candidate || !info || candidate->apiVersion != TSM_API_VERSION ||
        candidate->structSize < requiredHostSize || !candidate->log || !candidate->installInlineHook) {
        return 1;
    }
    info->name = "Custom Fields Probe";
    info->version = version;
    if (!MatchesInstalledBuild(*candidate)) {
        candidate->log("custom-fields-probe %s disabled: unsupported game build", info->version);
        return 0;
    }
    host = candidate;
    if (candidate->structSize >= offsetof(TsmHost, configInt) + sizeof(TsmHost::configInt) && candidate->configInt) {
        constexpr auto ini = "plugins\\CustomFields.ini";
        constexpr auto legacyIni = "plugins\\custom-fields.ini";
        constexpr auto section = "custom_fields";
        const auto readSetting = [&](const char* key, int fallback) {
            const auto legacy = candidate->configInt(legacyIni, section, key, fallback);
            return candidate->configInt(ini, section, key, legacy);
        };
        machineScalingRequested = readSetting("scale_machines", 1) != 0;
        hectaresPerMachine = std::clamp(readSetting("hectares_per_machine", 5), 1, 65535);
        maximumMachines = std::clamp(readSetting("max_machines", 5), 1, 63);
        maximumDrawDimension = std::clamp(readSetting("max_draw_dimension_m", 4000), 10, 4000);
        if (candidate->structSize >= offsetof(TsmHost, configString) + sizeof(TsmHost::configString) && candidate->configString) {
            const auto readKey = [&](const char* key, const char* fallback, custom_fields::KeyBinding& binding) {
                char legacy[64]{}, value[64]{};
                candidate->configString(legacyIni, section, key, legacy, sizeof(legacy), fallback);
                candidate->configString(ini, section, key, value, sizeof(value), legacy);
                if (!custom_fields::ParseKeyBinding(value, binding)) {
                    candidate->log("custom-fields-config invalid %s '%s'; using %s", key, value, fallback);
                    custom_fields::ParseKeyBinding(fallback, binding);
                }
            };
            readKey("draw_key", "F8", customDrawKey);
        }
    }
    candidate->log("custom-fields-config scale=%d hectares=%d machines=%d dimension=%d key=%d ctrl=%d alt=%d",
                   machineScalingRequested, hectaresPerMachine, maximumMachines, maximumDrawDimension,
                   customDrawKey.key, customDrawKey.ctrl, customDrawKey.alt);
    return 0;
}

extern "C" __declspec(dllexport) int TsmPluginStart()
{
    if (!host) {
        return 0;
    }
    if (!host->installInlineHook(host->exeBase + fieldRebuildRva, reinterpret_cast<void*>(ObserveRebuild),
                                 reinterpret_cast<void**>(&originalRebuild), fieldRebuildPrologue,
                                 sizeof(fieldRebuildPrologue), "Custom Fields field rebuild")) {
        host->log("custom-fields-probe disabled: field rebuild hook is unavailable");
        return 0;
    }
    host->log("custom-fields-probe %s active for WRSR 1.2.0.9", version);
    if (machineScalingRequested) {
        const auto* image = host->exeBase;
        if (std::memcmp(image + fieldDispatchAcceptedRva, fieldDispatchAcceptedInstructions,
                        sizeof(fieldDispatchAcceptedInstructions)) == 0 &&
            std::memcmp(image + fieldDispatchRejectedRva, fieldDispatchRejectedInstructions,
                        sizeof(fieldDispatchRejectedInstructions)) == 0 &&
            std::memcmp(image + fieldDispatchModeRva, fieldDispatchModeInstructions,
                        sizeof(fieldDispatchModeInstructions)) == 0 &&
            std::memcmp(image + vehicleUnavailableRva, vehicleUnavailableInstructions,
                        sizeof(vehicleUnavailableInstructions)) == 0 &&
            std::memcmp(image + vehicleArrivalRva, vehicleArrivalInstructions,
                        sizeof(vehicleArrivalInstructions)) == 0 &&
            std::memcmp(image + vehicleRouteAdvanceRva, vehicleRouteAdvanceInstructions,
                        sizeof(vehicleRouteAdvanceInstructions)) == 0) {
            fieldDispatchAccepted = host->exeBase + fieldDispatchAcceptedRva;
            fieldDispatchRejected = host->exeBase + fieldDispatchRejectedRva;
            fieldMachinesEnabled =
                host->installInlineHook(host->exeBase + fieldDispatchRva, reinterpret_cast<void*>(FieldDispatchThunk),
                    &originalFieldDispatchStep, fieldDispatchInstructions, sizeof(fieldDispatchInstructions),
                    "Custom Fields machine dispatch limit") &&
                host->installInlineHook(host->exeBase + fieldSowingRva, reinterpret_cast<void*>(FieldSowingThunk),
                    &originalFieldSowingStep, fieldSowingInstructions, sizeof(fieldSowingInstructions),
                    "Custom Fields sowing rate") &&
                host->installInlineHook(host->exeBase + fieldHarvestRva, reinterpret_cast<void*>(FieldHarvestThunk),
                    &originalFieldHarvestStep, fieldHarvestInstructions, sizeof(fieldHarvestInstructions),
                    "Custom Fields harvest rate");
        }
        host->log("custom-fields-work area-based machine limits %s",
                  fieldMachinesEnabled ? "active" : "disabled: game binding check failed");
        if (fieldMachinesEnabled) {
            const auto occupied = HookNativeCall(*host, occupiedFieldTickCallRva, occupiedFieldTickCall,
                                                 &ObserveFieldWork);
            const auto regular = HookNativeCall(*host, fieldTickCallRva, fieldTickCall, &ObserveFieldWork);
            host->log("custom-fields-work progress logging %s",
                      occupied && regular ? "active" : "limited: game binding check failed");
        }
    }
    const bool testRequested = ReadTestCenter(testCenter);
    const bool filterReady = host->installInlineHook(host->exeBase + sampleStepRva, reinterpret_cast<void*>(FieldClipThunk),
                                &originalFieldSampleStep, sampleStepInstructions, sizeof(sampleStepInstructions),
                                "Custom Fields sample filter") != 0;
    if (filterReady) {
        const auto* image = host->exeBase;
        const bool typeBindingsReady =
            std::memcmp(image + typeCategoryCheckRva, typeCategoryCheck, sizeof(typeCategoryCheck)) == 0 &&
            std::memcmp(image + typeConnectionsCheckRva, typeConnectionsCheck, sizeof(typeConnectionsCheck)) == 0 &&
            std::memcmp(image + typeMeshCheckRva, typeMeshCheck, sizeof(typeMeshCheck)) == 0;
        if (!typeBindingsReady) {
            host->log("custom-fields-draw disabled: field type metadata binding check failed");
            return 0;
        }
        if (std::memcmp(host->exeBase + removeFieldRva, removeFieldPrologue, sizeof(removeFieldPrologue)) == 0 &&
            std::memcmp(host->exeBase + removeFieldCallRva, removeFieldCall, sizeof(removeFieldCall)) == 0) {
            removeNativeField = reinterpret_cast<RemoveField>(host->exeBase + removeFieldRva);
        }
        extendedEnabled =
            host->installInlineHook(host->exeBase + gridStepRva, reinterpret_cast<void*>(FieldGridThunk),
                &originalFieldGridStep, gridStepInstructions, sizeof(gridStepInstructions),
                "Custom Fields expanded grid") &&
            host->installInlineHook(host->exeBase + clippedAreaStepRva,
                reinterpret_cast<void*>(FieldClippedAreaThunk), &originalFieldClippedAreaStep,
                areaStepInstructions, sizeof(areaStepInstructions), "Custom Fields clipped field area") &&
            host->installInlineHook(host->exeBase + fullAreaStepRva, reinterpret_cast<void*>(FieldFullAreaThunk),
                &originalFieldFullAreaStep, areaStepInstructions, sizeof(areaStepInstructions),
                "Custom Fields full field area");
        host->log("custom-fields-draw expanded grids %s", extendedEnabled ? "available" : "disabled");
        if (std::memcmp(host->exeBase + nextRowStepRva, nextRowInstructions, sizeof(nextRowInstructions)) == 0 &&
            std::memcmp(host->exeBase + scanAfterPrecheckRva, scanAfterPrecheckInstructions,
                        sizeof(scanAfterPrecheckInstructions)) == 0) {
            nextFieldRowStep = host->exeBase + nextRowStepRva;
            fieldScanAfterPrecheck = host->exeBase + scanAfterPrecheckRva;
            fullScanEnabled = host->installInlineHook(host->exeBase + firstRowStepRva,
                reinterpret_cast<void*>(FieldFirstRowThunk), &originalFieldFirstRowStep,
                firstRowInstructions, sizeof(firstRowInstructions), "Custom Fields start row") &&
                InstallShortJump(blockedRowStepRva, blockedRowInstructions,
                                 &FieldBlockedRowThunk, originalFieldBlockedRowStep) &&
                InstallShortJump(precheckStepRva, precheckInstructions,
                                 &FieldPrecheckThunk, originalFieldPrecheckStep) &&
                host->installInlineHook(host->exeBase + columnStepRva,
                    reinterpret_cast<void*>(FieldColumnThunk), &originalFieldColumnStep,
                    columnInstructions, sizeof(columnInstructions), "Custom Fields scan all columns");
        }
        host->log("custom-fields-draw full obstacle scan %s", fullScanEnabled ? "available" : "disabled");
        const auto ready = removeNativeField && fullScanEnabled &&
            StartFieldDrawing(*host, extendedEnabled, customDrawKey, maximumDrawDimension);
        host->log("custom-fields-draw %s", ready ? "placement active" : "disabled: game binding check failed");
        if (ready) {
            if (extendedEnabled) {
                host->log("custom-fields-draw collision index %s",
                          StartFieldCollisionIndex() ? "active" : "disabled: game binding check failed");
                host->log("custom-fields-draw removed-cell scan %s",
                          StartFieldRemovalScan() ? "active" : "disabled: game binding check failed");
                host->log("custom-fields-draw mesh neighbor scan %s",
                          StartFieldNeighborScan() ? "active" : "disabled: game binding check failed");
                host->log("custom-fields-draw primary mesh neighbor scan %s",
                          StartFieldPrimaryNeighborScan() ? "active" : "disabled: game binding check failed");
                host->log("custom-fields-draw skip outside cells %s",
                          StartFieldAcceptedCellHook() ? "active" : "disabled: game binding check failed");
            }
            const auto updates = extendedEnabled &&
                std::memcmp(image + queueFieldUpdateRva, queueFieldUpdateInstructions,
                            sizeof(queueFieldUpdateInstructions)) == 0 &&
                HookNativeCall(*host, buildingCommitCallRva, buildingCommitCall, &ObserveBuildingCommit);
            host->log("custom-fields-draw expanded field building updates %s",
                      updates ? "active" : "disabled: game binding check failed");
            const auto snapshots = StartFieldSnapshots(*host, &CollectSavedFields, &RestoreSavedFields,
                                                       &ClearFieldBoundaries);
            host->log("custom-fields-save %s", snapshots ? "snapshot hooks active" : "snapshot hook unavailable");
        }
    } else {
        host->log("custom-fields-draw disabled: sample filter hook is unavailable");
    }
    if (testRequested) {
        clipEnabled = filterReady;
        if (clipEnabled) {
            host->log("custom-fields-probe L-shape enabled near (%.2f,%.2f,%.2f)",
                      testCenter.x, testCenter.y, testCenter.z);
        } else {
            host->log("custom-fields-probe L-shape disabled: sample filter hook is unavailable");
        }
    }
    return 0;
}
