#pragma once

#include "field_store.h"

struct TsmHost;

using ReadPlacedFields = std::vector<custom_fields::SavedBoundary> (*)(const void* world);
using ApplyPlacedFields = std::size_t (*)(const void* world,
    std::span<const custom_fields::SavedBoundary> records);
using ClearPlacedFields = void (*)();

bool StartFieldSnapshots(const TsmHost& host, ReadPlacedFields collect,
                         ApplyPlacedFields restore, ClearPlacedFields clear);
