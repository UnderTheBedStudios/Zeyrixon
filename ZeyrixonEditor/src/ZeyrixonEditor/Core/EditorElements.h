#pragma once

#include <Zeyrixon/Core/Application.h>
#include <Zeyrixon/ImGui/ImGuiLayer.h>

namespace ImGui
{
    // Custom gradient rendering layered onto ImGui's normal button interaction behavior.
    bool NostalgiaButton(const char* label, const ImVec2& sizeArg = ImVec2(0, 0), ImGuiButtonFlags flags = ImGuiButtonFlags_None);
    bool NostalgiaInputText(const char* label, char* buffer, size_t bufferSize, ImGuiInputTextFlags flags = ImGuiInputTextFlags_None);
    bool NostalgiaBeginPanel(const char* name, bool* open = nullptr, ImGuiWindowFlags flags = ImGuiWindowFlags_None);
    bool NostalgiaBeginTabItem(const char* label, bool* open = nullptr, ImGuiTabItemFlags flags = ImGuiTabItemFlags_None);
    void NostalgiaEndTabItem();

    bool NostalgiaCheckbox(const char* label, bool* v);

    bool NostalgicTreeNodeBehavior(ImGuiID id, ImGuiTreeNodeFlags flags, const char* label, const char* label_end = nullptr);

    bool NostalgiaCollapsingHeader(const char* label, ImGuiTreeNodeFlags flags = 0);

    bool NostalgiaBeginCombo(const char* label, const char* preview_value, ImGuiComboFlags flags = ImGuiComboFlags_None);

    const char* NostalgiaComboItemsGetter(void* user_data, int idx);

    float NostalgiaComboPopupMaxHeight(int items_count);

    bool NostalgiaComboDef(const char* label, int* current_item, const char* (*getter)(void* user_data, int idx), void* user_data, int items_count, int popup_max_height_in_items);

    bool NostalgiaCombo(const char* label, int* current_item, const char* const items[], int items_count, int height_in_items = -1);

    static const ImGuiDataTypeInfo GDataTypeInfo[] =
    {
        { sizeof(char),             "S8",   "%d",   "%d"    },  // ImGuiDataType_S8
        { sizeof(unsigned char),    "U8",   "%u",   "%u"    },
        { sizeof(short),            "S16",  "%d",   "%d"    },  // ImGuiDataType_S16
        { sizeof(unsigned short),   "U16",  "%u",   "%u"    },
        { sizeof(int),              "S32",  "%d",   "%d"    },  // ImGuiDataType_S32
        { sizeof(unsigned int),     "U32",  "%u",   "%u"    },
    #ifdef _MSC_VER
        { sizeof(ImS64),            "S64",  "%I64d","%I64d" },  // ImGuiDataType_S64
        { sizeof(ImU64),            "U64",  "%I64u","%I64u" },
    #else
        { sizeof(ImS64),            "S64",  "%lld", "%lld"  },  // ImGuiDataType_S64
        { sizeof(ImU64),            "U64",  "%llu", "%llu"  },
    #endif
        { sizeof(float),            "float", "%.3f","%f"    },  // ImGuiDataType_Float (float are promoted to double in va_arg)
        { sizeof(double),           "double","%f",  "%lf"   },  // ImGuiDataType_Double
        { sizeof(bool),             "bool", "%d",   "%d"    },  // ImGuiDataType_Bool
        { 0,                        "char*","%s",   "%s"    },  // ImGuiDataType_String
    };

    static const ImU32 GDefaultRgbaColorMarkers[4] =
    {
        IM_COL32(240,20,20,255), IM_COL32(20,240,20,255), IM_COL32(20,20,240,255), IM_COL32(140,140,140,255)
    };

    static const float          DRAGDROP_HOLD_TO_OPEN_TIMER = 0.70f;
    static const float          DRAG_MOUSE_THRESHOLD_FACTOR = 0.50f;

    static bool TempInputIsClampEnabled(ImGuiSliderFlags flags, ImGuiDataType data_type, const void* p_min, const void* p_max)
    {
        if ((flags & ImGuiSliderFlags_ClampOnInput) && (p_min != NULL || p_max != NULL))
        {
            const int clamp_range_dir = (p_min != NULL && p_max != NULL) ? ImGui::DataTypeCompare(data_type, p_min, p_max) : 0; // -1 when *p_min < *p_max, == 0 when *p_min == *p_max
            if (p_min == NULL || p_max == NULL || clamp_range_dir < 0)
                return true;
            if (clamp_range_dir == 0)
                return ImGui::DataTypeIsZero(data_type, p_min) ? ((flags & ImGuiSliderFlags_ClampZeroRange) != 0) : true;
        }
        return false;
    }

    bool XYZDragScalar(const char* label, ImGuiDataType data_type, void* p_data, float v_speed, const void* p_min, const void* p_max, const char* format, ImGuiSliderFlags flags);

    bool XYZDragScalarN(const char* label, ImGuiDataType data_type, void* p_data, int components, float v_speed, const void* p_min, const void* p_max, const char* format, ImGuiSliderFlags flags);

    bool XYZDragFloat3(const char* label, float v[3], float v_speed = 1.f, float v_min = 0.0f, float v_max = 0.0f, const char* format = "%.3f", ImGuiSliderFlags flags = 0);
}
