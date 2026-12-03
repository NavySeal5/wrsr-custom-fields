#pragma once

#include "field_shape.h"
#include "key_binding.h"
#include <array>
#include <vector>

struct TsmHost;

struct NativeFieldType {
    std::array<char, 256> asset;
    custom_fields::FieldGrid grid;
    custom_fields::Point entrance;
    custom_fields::Point inside;
    custom_fields::FieldEdge edge;
};

bool ReadNativeFieldType(const void* type, NativeFieldType& field);

struct DrawnFieldPlacement {
    std::span<const custom_fields::Point> boundary;
    custom_fields::Point entrance;
    custom_fields::FieldGrid grid;
    bool rebuilt = false;
    bool applied = false;
    std::size_t kept = 0;
    void* createdField = nullptr;
    const wchar_t* issue = nullptr;
};

DrawnFieldPlacement* CurrentDrawnFieldPlacement();
bool CaptureNativeFields(const void* world, std::vector<const void*>& entries);
bool RemoveRejectedField(void* world, void* field, std::span<const void* const> previousFields);
bool StartFieldDrawing(const TsmHost& host, bool extended, custom_fields::KeyBinding drawKey, int maxDimension);
void ResetFieldDrawing();
void NotifyFieldDrawing(const wchar_t* message);
