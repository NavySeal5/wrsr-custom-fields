#include "../src/field_probe.cpp"

#include <cassert>

namespace {

template <typename Value>
void WriteNative(void* object, std::size_t offset, const Value& value)
{
    std::memcpy(static_cast<unsigned char*>(object) + offset, &value, sizeof(value));
}

template <typename Entry>
void WriteNativeVector(void* object, std::size_t offset, std::span<Entry> entries)
{
    const auto begin = reinterpret_cast<std::uintptr_t>(entries.data());
    const auto end = begin + entries.size_bytes();
    WriteNative(object, offset, SampleRange{begin, end, end});
}

} // namespace

int main()
{
    // Use the game values so that swapping the mode constants fails this test.
    constexpr int tractorMode = 65;
    constexpr int combineMode = -1;
    fieldMachinesEnabled = true;
    std::array<unsigned char, 0x1000> field{}, farm{};
    std::array<unsigned char, 0x8648> type{};
    std::array<std::array<unsigned char, 0x1750>, 3> vehicles{};
    const NativeSkill skills[]{{harvestSkill, 25, 0}, {sowingSkill, 20, 0}};
    WriteNativeVector(type.data(), vehicleSkillsOffset, std::span<const NativeSkill>(skills));

    const void* fleet[]{vehicles[0].data(), vehicles[1].data(), vehicles[2].data()};
    WriteNativeVector(farm.data(), vehiclesAtBuildingOffset, std::span<const void*>(fleet));
    for (auto& vehicle : vehicles) {
        WriteNative(vehicle.data(), vehicleTypeOffset, type.data());
        WriteNative(vehicle.data(), vehicleModeOffset, tractorMode);
    }
    auto* const first = vehicles[0].data();
    auto* const second = vehicles[1].data();
    const auto* const candidate = fleet[2];

    WriteNative(field.data(), fieldAreaOffset, 480.53198f);
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, candidate) == 1);

    // The game can keep the live destination after the route list has changed.
    const void* returnRoute[]{farm.data()};
    WriteNativeVector(first, vehicleDestinationsOffset, std::span<const void*>(returnRoute));
    WriteNative(first, vehicleTargetBuildingOffset, field.data());
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, candidate) == 0);
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, first) == 1);

    WriteNative(field.data(), fieldAreaOffset, 500.0f);
    const void* residents[]{first};
    WriteNativeVector(field.data(), vehiclesAtBuildingOffset, std::span<const void*>(residents));
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, candidate) == 1);

    const void* route[]{farm.data(), field.data()};
    WriteNativeVector(second, vehicleDestinationsOffset, std::span<const void*>(route));
    WriteNative(second, vehicleDestinationIndexOffset, 1);
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, candidate) == 0);
    WriteNative(field.data(), fieldAreaOffset, 1000.0f);
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, candidate) == 1);
    WriteNative(field.data(), fieldAreaOffset, 812.0f);

    // A cached destination takes precedence over a stale route entry.
    WriteNative(second, vehicleTargetBuildingOffset, farm.data());
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, candidate) == 1);

    // A queued trip already has a route before the game selects an index.
    const void* fieldRoute[]{field.data()};
    WriteNative(second, vehicleTargetBuildingOffset, static_cast<const void*>(nullptr));
    WriteNativeVector(second, vehicleDestinationsOffset, std::span<const void*>(fieldRoute));
    WriteNative(second, vehicleDestinationIndexOffset, -1);
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, candidate) == 0);

    WriteNative(second, vehicleModeOffset, combineMode);
    assert(CheckFieldDispatch(farm.data(), field.data(), sowingSkill, candidate) == 1);
    assert(CheckFieldDispatch(farm.data(), field.data(), harvestSkill, candidate) == 1);
    WriteNative(first, vehicleModeOffset, combineMode);
    assert(CheckFieldDispatch(farm.data(), field.data(), harvestSkill, candidate) == 0);
}
