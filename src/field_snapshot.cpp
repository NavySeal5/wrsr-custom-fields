#include "field_snapshot.h"
#include "field_drawing.h"
#include "native_call_hook.h"

#include <bcrypt.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

namespace fs = std::filesystem;
using custom_fields::SnapshotKey;

constexpr std::size_t worldRva = 0xA1EF20;
constexpr std::size_t savePathOffset = 0xA20;
constexpr std::size_t nativeSaveRva = 0x450F50;
constexpr std::size_t nativeLoadRva = 0x455300;
constexpr std::uintmax_t maxCompanionBytes = 128 * 1024 * 1024;
constexpr wchar_t companionName[] = L"custom-fields.dat";

using SaveFunction = void (*)(void*);
using LoadFunction = void (*)();
const TsmHost* host = nullptr;
SaveFunction nativeSave = nullptr;
LoadFunction nativeLoad = nullptr;
ReadPlacedFields collectFields = nullptr;
ApplyPlacedFields restoreFields = nullptr;
ClearPlacedFields clearFields = nullptr;
bool snapshotsEnabled = false;

bool ReadSlot(const void* world, char (&slot)[120])
{
    __try {
        if (world != host->exeBase + worldRva) {
            return false;
        }
        std::memcpy(slot, static_cast<const unsigned char*>(world) + savePathOffset, sizeof(slot));
        return std::memchr(slot, 0, sizeof(slot)) != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

fs::path SaveDirectory(const void* world)
{
    char slot[120]{};
    if (!ReadSlot(world, slot) || (std::strncmp(slot, "save/", 5) != 0 &&
        std::strncmp(slot, "save\\", 5) != 0)) {
        return {};
    }
    const char* name = slot + 5;
    if (!*name || std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0 ||
        std::strpbrk(name, "\\/:*?\"<>|")) {
        return {};
    }
    for (auto next = name; *next; ++next) {
        if (static_cast<unsigned char>(*next) < 32) {
            return {};
        }
    }

    wchar_t exe[4096]{};
    const auto length = GetModuleFileNameW(static_cast<HMODULE>(host->exeModule), exe,
                                           static_cast<DWORD>(std::size(exe)));
    if (!length || length >= std::size(exe)) {
        return {};
    }
    return fs::path(exe).parent_path() / L"media_soviet" / L"save" / name;
}

bool HashFile(const fs::path& path, std::span<unsigned char, 32> digest)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) {
        return false;
    }
    bool ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    std::array<unsigned char, 64 * 1024> buffer{};
    while (ok && in) {
        in.read(reinterpret_cast<char*>(buffer.data()), buffer.size());
        const auto count = in.gcount();
        if (count) {
            ok = BCryptHashData(hash, buffer.data(), static_cast<ULONG>(count), 0) >= 0;
        }
    }
    ok = ok && in.eof() &&
        BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0;
    if (hash) {
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return ok;
}

bool Snapshot(const fs::path& directory, SnapshotKey& key)
{
    auto bytes = std::span(key);
    return HashFile(directory / L"header.bin", bytes.first<32>()) &&
        HashFile(directory / L"buildings_game.bin", bytes.last<32>());
}

bool WriteAtomic(const fs::path& path, const std::string& contents)
{
    if (contents.size() > maxCompanionBytes) {
        return false;
    }
    auto temporary = path;
    temporary += L".tmp." + std::to_wstring(GetCurrentProcessId());
    const auto file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const auto size = static_cast<DWORD>(contents.size());
    const bool saved = WriteFile(file, contents.data(), size, &written, nullptr) &&
        written == size && FlushFileBuffers(file);
    CloseHandle(file);
    if (saved && MoveFileExW(temporary.c_str(), path.c_str(),
                            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return true;
    }
    DeleteFileW(temporary.c_str());
    return false;
}

void SaveAfterGame(void* world)
{
    if (!snapshotsEnabled) {
        nativeSave(world);
        return;
    }
    fs::path before;
    fs::file_time_type previous{};
    std::error_code beforeError;
    try {
        before = SaveDirectory(world);
        if (!before.empty()) {
            previous = fs::last_write_time(before / L"header.bin", beforeError);
        }
    } catch (const std::exception&) {
        before.clear();
    }
    nativeSave(world);
    try {
        const auto directory = SaveDirectory(world);
        if (directory.empty()) {
            return;
        }
        const auto after = fs::last_write_time(directory / L"header.bin");
        if (before == directory && !beforeError && previous == after) {
            host->log("custom-fields-save native snapshot did not change");
            return;
        }
        const auto path = directory / companionName;
        const auto records = collectFields(world);
        if (records.empty() && !fs::exists(path)) {
            return;
        }
        SnapshotKey key{};
        std::ostringstream bytes;
        if (Snapshot(directory, key) && custom_fields::WriteBoundaries(bytes, key, records) &&
            WriteAtomic(path, bytes.str())) {
            host->log("custom-fields-save wrote %zu boundaries", records.size());
            return;
        }
    } catch (const std::exception&) {
        // Keep the last complete companion file if encoding or IO fails.
    }
    host->log("custom-fields-save could not write boundaries for this save");
    NotifyFieldDrawing(L"The game saved the fields. Custom Fields could not save the outlines.");
}

void LoadAfterGame()
{
    if (!snapshotsEnabled) {
        nativeLoad();
        return;
    }
    clearFields();
    nativeLoad();
    try {
        const auto world = host->exeBase + worldRva;
        const auto directory = SaveDirectory(world);
        if (directory.empty()) {
            return;
        }
        const auto path = directory / companionName;
        if (!fs::exists(path)) {
            return;
        }
        SnapshotKey key{};
        std::vector<custom_fields::SavedBoundary> records;
        std::ifstream data(path, std::ios::binary);
        if (fs::file_size(path) <= maxCompanionBytes && Snapshot(directory, key) &&
            custom_fields::ReadBoundaries(data, key, records)) {
            const auto restored = restoreFields(world, records);
            host->log("custom-fields-save restored %zu of %zu boundaries", restored, records.size());
            if (restored != records.size()) {
                NotifyFieldDrawing(L"Custom Fields could not match some outlines to the saved fields.");
            }
            return;
        }
    } catch (const std::exception&) {
        // Native cells remain available when the companion cannot be read.
    }
    host->log("custom-fields-save refused a damaged or mismatched companion file");
    NotifyFieldDrawing(L"Custom Fields could not read the outlines for this save.");
}

} // namespace

bool StartFieldSnapshots(const TsmHost& candidate, ReadPlacedFields collect,
                         ApplyPlacedFields restore, ClearPlacedFields clear)
{
    host = &candidate;
    nativeSave = reinterpret_cast<SaveFunction>(host->exeBase + nativeSaveRva);
    nativeLoad = reinterpret_cast<LoadFunction>(host->exeBase + nativeLoadRva);
    collectFields = collect;
    restoreFields = restore;
    clearFields = clear;
    constexpr unsigned char load[]{0xE8, 0xF0, 0x52, 0x1A, 0x00};
    constexpr unsigned char firstSave[]{0xE8, 0x82, 0xD5, 0x11, 0x00};
    constexpr unsigned char secondSave[]{0xE8, 0x10, 0xD3, 0x11, 0x00};
    constexpr unsigned char thirdSave[]{0xE8, 0x06, 0xD1, 0x11, 0x00};
    if (std::memcmp(host->exeBase + 0x2B000B, load, sizeof(load)) ||
        std::memcmp(host->exeBase + 0x3339C9, firstSave, sizeof(firstSave)) ||
        std::memcmp(host->exeBase + 0x333C3B, secondSave, sizeof(secondSave)) ||
        std::memcmp(host->exeBase + 0x333E45, thirdSave, sizeof(thirdSave))) {
        return false;
    }
    snapshotsEnabled = HookNativeCall(*host, 0x2B000B, load, &LoadAfterGame) &&
        HookNativeCall(*host, 0x3339C9, firstSave, &SaveAfterGame) &&
        HookNativeCall(*host, 0x333C3B, secondSave, &SaveAfterGame) &&
        HookNativeCall(*host, 0x333E45, thirdSave, &SaveAfterGame);
    return snapshotsEnabled;
}
