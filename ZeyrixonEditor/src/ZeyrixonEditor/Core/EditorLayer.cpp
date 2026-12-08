#include <cstring>
#include <ZeyrixonEditor/Core/EditorLayer.h>
#include <Zeyrixon/Embedded/EmbeddedResources.h>
#include <Zeyrixon/ImGui/ImGuiLayer.h>
#include <Zeyrixon/Events/MouseEvent.h>
#include <Zeyrixon/Core/Application.h>
#include <Zeyrixon/World/ComponentRegistry.h>
#include <Zeyrixon/Renderer/WorldRenderer.h>
#include <Zeyrixon/Renderer/Picking.h>
#include <Zeyrixon/Renderer/Mesh.h>
#include <Zeyrixon/Scripting/ScriptEngine.h>
#include <Zeyrixon/Renderer/DebugRenderer.h>
#include <Zeyrixon/Physics/Collider.h>

#include <imgui_internal.h>
#include <ImGuizmo.h>

#include <glad/glad.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <tinyfiledialogs.h>

#include <pugixml.hpp>

#include <filesystem>
#include <functional>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <limits>

namespace fs = std::filesystem;

namespace
{
    fs::path GetThemeDirectory()
    {
        const char* appData = std::getenv("APPDATA");
        const char* home = std::getenv("HOME");
        fs::path base = appData ? fs::path(appData) : (home ? fs::path(home) / ".config" : fs::current_path());
        return base / "Zeyrixon" / "themes";
    }

    bool IsSafeThemeName(const std::string& name)
    {
        return !name.empty() && name != "." && name != ".." && name.find_first_of("/\\") == std::string::npos;
    }
}

namespace ImGui
{
    // Custom gradient rendering layered onto ImGui's normal button interaction behavior.
    bool NostalgiaButton(const char* label, const ImVec2& sizeArg = ImVec2(0, 0), ImGuiButtonFlags flags = ImGuiButtonFlags_None)
    {
        auto* imguiLayer = Zeyrixon::Application::Get().GetImGuiLayer();
        if (!imguiLayer || !imguiLayer->IsNostalgiaEnabled())
            return ButtonEx(label, sizeArg, flags);

        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;

        ImGuiContext& context = *GImGui;
        const ImGuiStyle& style = context.Style;
        const ImGuiID id = window->GetID(label);
        const char* labelEnd = FindRenderedTextEnd(label);
        const ImVec2 labelSize = CalcTextSize(label, labelEnd, false);
        const ImVec2 pos = window->DC.CursorPos;
        const ImVec2 size = CalcItemSize(sizeArg,
            labelSize.x + style.FramePadding.x * 2.0f,
            labelSize.y + style.FramePadding.y * 2.0f);
        const ImRect bounds(pos, ImVec2(pos.x + size.x, pos.y + size.y));
        ItemSize(size, style.FramePadding.y);
        if (!ItemAdd(bounds, id))
            return false;

        bool hovered = false;
        bool held = false;
        const bool pressed = ButtonBehavior(bounds, id, &hovered, &held, flags);
        ImVec4 baseColor = style.Colors[held ? ImGuiCol_ButtonActive
            : hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button];
        auto adjustBrightness = [](ImVec4 color, float amount)
        {
            color.x = ImClamp(color.x + amount, 0.0f, 1.0f);
            color.y = ImClamp(color.y + amount, 0.0f, 1.0f);
            color.z = ImClamp(color.z + amount, 0.0f, 1.0f);
            return color;
        };
        const ImU32 top = GetColorU32(adjustBrightness(baseColor, 0.12f));
        const ImU32 bottom = GetColorU32(adjustBrightness(baseColor, -0.12f));

        RenderNavCursor(bounds, id);
        const int vertexStart = window->DrawList->VtxBuffer.Size;
        window->DrawList->AddRectFilled(bounds.Min, bounds.Max, top, style.FrameRounding);
        ShadeVertsLinearColorGradientKeepAlpha(window->DrawList, vertexStart,
            window->DrawList->VtxBuffer.Size, bounds.Min, ImVec2(bounds.Min.x, bounds.Max.y), top, bottom);
        const ImU32 border = GetColorU32(style.Colors[ImGuiCol_Border]);
        window->DrawList->AddRect(bounds.Min, bounds.Max, border, style.FrameRounding, 0, 1.0f);

        if (context.LogEnabled)
            LogSetNextTextDecoration("[", "]");
        RenderTextClipped(
            ImVec2(bounds.Min.x + style.FramePadding.x, bounds.Min.y + style.FramePadding.y),
            ImVec2(bounds.Max.x - style.FramePadding.x, bounds.Max.y - style.FramePadding.y),
            label, labelEnd, &labelSize, style.ButtonTextAlign, &bounds);
        return pressed;
    }

    bool NostalgiaCheckbox(const char* label, bool* v)
    {
        auto* imguiLayer = Zeyrixon::Application::Get().GetImGuiLayer();
        if (!imguiLayer || !imguiLayer->IsNostalgiaEnabled())
            return Checkbox(label, v);

        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;

        ImGuiContext& g = *GImGui;
        const ImGuiStyle& style = g.Style;
        const ImGuiID id = window->GetID(label);
        const char* label_end = FindRenderedTextEnd(label);
        const ImVec2 label_size = CalcTextSize(label, label_end, false);

        const float square_sz = GetFrameHeight();
        const ImVec2 pos = window->DC.CursorPos;
        const float total_width = square_sz + (label_size.x > 0.0f ? style.ItemInnerSpacing.x + label_size.x : 0.0f);
        const float total_height = label_size.y + style.FramePadding.y * 2.0f;
        const ImRect total_bb(pos, ImVec2(pos.x + total_width, pos.y + total_height));
        ItemSize(total_bb, style.FramePadding.y);
        const bool is_visible = ItemAdd(total_bb, id);
        const bool is_multi_select = (g.LastItemData.ItemFlags & ImGuiItemFlags_IsMultiSelect) != 0;
        if (!is_visible)
            if (!is_multi_select || !g.BoxSelectState.UnclipMode || !g.BoxSelectState.UnclipRect.Overlaps(total_bb)) // Extra layer of "no logic clip" for box-select support
            {
                IMGUI_TEST_ENGINE_ITEM_INFO(id, label, g.LastItemData.StatusFlags | ImGuiItemStatusFlags_Checkable | (*v ? ImGuiItemStatusFlags_Checked : 0));
                return false;
            }

        // Range-Selection/Multi-selection support (header)
        bool checked = *v;
        if (is_multi_select)
            MultiSelectItemHeader(id, &checked, NULL);

        bool hovered, held;
        bool pressed = ButtonBehavior(total_bb, id, &hovered, &held);

        ImVec4 baseColor = style.Colors[held ? ImGuiCol_FrameBgActive
            : hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg];
        auto adjustBrightness = [](ImVec4 color, float amount)
        {
            color.x = ImClamp(color.x + amount, 0.0f, 1.0f);
            color.y = ImClamp(color.y + amount, 0.0f, 1.0f);
            color.z = ImClamp(color.z + amount, 0.0f, 1.0f);
            return color;
        };
        const ImU32 top = GetColorU32(adjustBrightness(baseColor, 0.12f));
        const ImU32 bottom = GetColorU32(adjustBrightness(baseColor, -0.12f));

        // Range-Selection/Multi-selection support (footer)
        if (is_multi_select)
            MultiSelectItemFooter(id, &checked, &pressed, ImGuiMultiSelectFlags_CheckboxMode_);
        else if (pressed)
            checked = !checked;

        if (*v != checked)
        {
            *v = checked;
            pressed = true; // return value
            MarkItemEdited(id);
        }

        const ImRect check_bb(pos, ImVec2(pos.x + square_sz, pos.y + square_sz));
        const bool mixed_value = (g.LastItemData.ItemFlags & ImGuiItemFlags_MixedValue) != 0;
        if (is_visible)
        {
            RenderNavCursor(total_bb, id);
            ImU32 check_col = GetColorU32(ImGuiCol_CheckMark);
            const int vertex_start = window->DrawList->VtxBuffer.Size;
            window->DrawList->AddRectFilled(check_bb.Min, check_bb.Max, top, style.FrameRounding);
            ShadeVertsLinearColorGradientKeepAlpha(window->DrawList, vertex_start,
                window->DrawList->VtxBuffer.Size, check_bb.Min, ImVec2(check_bb.Min.x, check_bb.Max.y), top, bottom);
            window->DrawList->AddRect(check_bb.Min, check_bb.Max, GetColorU32(style.Colors[ImGuiCol_Border]), style.FrameRounding);
            if (mixed_value)
            {
                // Undocumented tristate/mixed/indeterminate checkbox (#2644)
                // This may seem awkwardly designed because the aim is to make ImGuiItemFlags_MixedValue supported by all widgets (not just checkbox)
                ImVec2 pad(ImMax(1.0f, IM_TRUNC(square_sz / 3.6f)), ImMax(1.0f, IM_TRUNC(square_sz / 3.6f)));
                window->DrawList->AddRectFilled(
                    ImVec2(check_bb.Min.x + pad.x, check_bb.Min.y + pad.y),
                    ImVec2(check_bb.Max.x - pad.x, check_bb.Max.y - pad.y), check_col, style.FrameRounding);
            }
            else if (*v)
            {
                const float pad = ImMax(1.0f, IM_TRUNC(square_sz / 6.0f));
                RenderCheckMark(window->DrawList, ImVec2(check_bb.Min.x + pad, check_bb.Min.y + pad), check_col, square_sz - pad * 2.0f);
            }
        }
        const ImVec2 label_pos = ImVec2(check_bb.Max.x + style.ItemInnerSpacing.x, check_bb.Min.y + style.FramePadding.y);
        if (g.LogEnabled)
            LogRenderedText(&label_pos, mixed_value ? "[~]" : *v ? "[x]" : "[ ]");
        if (is_visible && label_size.x > 0.0f)
            RenderText(label_pos, label, label_end, false);

        IMGUI_TEST_ENGINE_ITEM_INFO(id, label, g.LastItemData.StatusFlags | ImGuiItemStatusFlags_Checkable | (*v ? ImGuiItemStatusFlags_Checked : 0));
        return pressed;
    }

    bool NostalgicTreeNodeBehavior(ImGuiID id, ImGuiTreeNodeFlags flags, const char* label, const char* label_end = nullptr)
    {
        auto* imguiLayer = Zeyrixon::Application::Get().GetImGuiLayer();
        if (!imguiLayer || !imguiLayer->IsNostalgiaEnabled() || !(flags & ImGuiTreeNodeFlags_Framed))
            return TreeNodeBehavior(id, flags, label, label_end);

        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;

        ImGuiContext& g = *GImGui;
        const ImGuiStyle& style = g.Style;
        if (!label_end)
            label_end = FindRenderedTextEnd(label);
        const ImVec2 label_size = CalcTextSize(label, label_end, false);
        const ImVec2 padding = style.FramePadding;
        const float text_offset_y = ImMax(style.FramePadding.y, window->DC.CurrLineTextBaseOffset);
        const float frame_height = label_size.y + padding.y * 2.0f;
        const bool span_all_columns = (flags & ImGuiTreeNodeFlags_SpanAllColumns) != 0 && g.CurrentTable != NULL;
        const bool span_label_width = (flags & ImGuiTreeNodeFlags_SpanLabelWidth) != 0;

        ImRect frame_bb;
        frame_bb.Min.x = span_all_columns ? window->ParentWorkRect.Min.x
            : (flags & ImGuiTreeNodeFlags_SpanFullWidth) ? window->WorkRect.Min.x : window->DC.CursorPos.x;
        frame_bb.Min.y = window->DC.CursorPos.y + (text_offset_y - padding.y);
        frame_bb.Max.x = span_all_columns ? window->ParentWorkRect.Max.x
            : span_label_width ? window->DC.CursorPos.x + g.FontSize + label_size.x + padding.x * 3.0f
            : window->WorkRect.Max.x;
        frame_bb.Max.y = frame_bb.Min.y + frame_height;
        const float outer_extend = IM_TRUNC(window->WindowPadding.x * 0.5f);
        frame_bb.Min.x -= outer_extend;
        frame_bb.Max.x += outer_extend;

        const bool hovered = window == g.HoveredWindow && IsMouseHoveringRect(frame_bb.Min, frame_bb.Max);
        const bool held = g.ActiveId == id;
        const ImGuiCol color_index = held && hovered ? ImGuiCol_HeaderActive
            : hovered ? ImGuiCol_HeaderHovered : ImGuiCol_Header;
        const ImVec4 base_color = style.Colors[color_index];
        auto adjust_brightness = [](ImVec4 color, float amount)
        {
            color.x = ImClamp(color.x + amount, 0.0f, 1.0f);
            color.y = ImClamp(color.y + amount, 0.0f, 1.0f);
            color.z = ImClamp(color.z + amount, 0.0f, 1.0f);
            return color;
        };
        const ImU32 top = GetColorU32(adjust_brightness(base_color, 0.12f));
        const ImU32 bottom = GetColorU32(adjust_brightness(base_color, -0.12f));
        const int vertex_start = window->DrawList->VtxBuffer.Size;
        window->DrawList->AddRectFilled(frame_bb.Min, frame_bb.Max, top, style.FrameRounding);
        ShadeVertsLinearColorGradientKeepAlpha(window->DrawList, vertex_start,
            window->DrawList->VtxBuffer.Size, frame_bb.Min, ImVec2(frame_bb.Min.x, frame_bb.Max.y), top, bottom);

        ImVec4 header = g.Style.Colors[ImGuiCol_Header];
        ImVec4 header_hovered = g.Style.Colors[ImGuiCol_HeaderHovered];
        ImVec4 header_active = g.Style.Colors[ImGuiCol_HeaderActive];
        g.Style.Colors[ImGuiCol_Header].w = 0.0f;
        g.Style.Colors[ImGuiCol_HeaderHovered].w = 0.0f;
        g.Style.Colors[ImGuiCol_HeaderActive].w = 0.0f;
        const bool is_open = TreeNodeBehavior(id, flags, label, label_end);
        g.Style.Colors[ImGuiCol_Header] = header;
        g.Style.Colors[ImGuiCol_HeaderHovered] = header_hovered;
        g.Style.Colors[ImGuiCol_HeaderActive] = header_active;
        return is_open;
    }

    bool NostalgiaCollapsingHeader(const char* label, ImGuiTreeNodeFlags flags = 0)
    {
        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;
        const ImGuiID id = window->GetID(label);
        return NostalgicTreeNodeBehavior(id, flags | ImGuiTreeNodeFlags_CollapsingHeader, label);
    }

    bool NostalgiaBeginCombo(const char* label, const char* preview_value, ImGuiComboFlags flags = ImGuiComboFlags_None)
    {
        auto* imguiLayer = Zeyrixon::Application::Get().GetImGuiLayer();
        if (!imguiLayer || !imguiLayer->IsNostalgiaEnabled())
            return BeginCombo(label, preview_value, flags);

        ImGuiContext& g = *GImGui;
        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;
        const ImGuiStyle& style = g.Style;
        const char* label_end = FindRenderedTextEnd(label);
        const ImVec2 label_size = CalcTextSize(label, label_end, false);
        const float arrow_size = (flags & ImGuiComboFlags_NoArrowButton) ? 0.0f : GetFrameHeight();
        const float preview_width = ((flags & ImGuiComboFlags_WidthFitPreview) && preview_value != NULL)
            ? CalcTextSize(preview_value, NULL, false).x : 0.0f;
        const float width = (flags & ImGuiComboFlags_NoPreview) ? arrow_size
            : (flags & ImGuiComboFlags_WidthFitPreview)
                ? arrow_size + preview_width + style.FramePadding.x * 2.0f : CalcItemWidth();
        const ImVec2 pos = window->DC.CursorPos;
        const float height = label_size.y + style.FramePadding.y * 2.0f;
        const ImRect frame_bb(pos, ImVec2(pos.x + width, pos.y + height));
        const ImGuiID id = window->GetID(label);
        const bool hovered = window == g.HoveredWindow && IsMouseHoveringRect(frame_bb.Min, frame_bb.Max);
        const bool held = g.ActiveId == id;
        const ImGuiCol color_index = held && hovered ? ImGuiCol_FrameBgActive
            : hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg;
        ImVec4 base_color = style.Colors[color_index];
        base_color.x = ImClamp(base_color.x + 0.12f, 0.0f, 1.0f);
        base_color.y = ImClamp(base_color.y + 0.12f, 0.0f, 1.0f);
        base_color.z = ImClamp(base_color.z + 0.12f, 0.0f, 1.0f);
        const ImU32 top = GetColorU32(base_color);
        base_color = style.Colors[color_index];
        base_color.x = ImClamp(base_color.x - 0.12f, 0.0f, 1.0f);
        base_color.y = ImClamp(base_color.y - 0.12f, 0.0f, 1.0f);
        base_color.z = ImClamp(base_color.z - 0.12f, 0.0f, 1.0f);
        const ImU32 bottom = GetColorU32(base_color);
        const int vertex_start = window->DrawList->VtxBuffer.Size;
        window->DrawList->AddRectFilled(frame_bb.Min, frame_bb.Max, top, style.FrameRounding);
        ShadeVertsLinearColorGradientKeepAlpha(window->DrawList, vertex_start,
            window->DrawList->VtxBuffer.Size, frame_bb.Min, ImVec2(frame_bb.Min.x, frame_bb.Max.y), top, bottom);

        const ImVec4 transparent(0.0f, 0.0f, 0.0f, 0.0f);
        PushStyleColor(ImGuiCol_FrameBg, transparent);
        PushStyleColor(ImGuiCol_FrameBgHovered, transparent);
        PushStyleColor(ImGuiCol_FrameBgActive, transparent);
        PushStyleColor(ImGuiCol_Button, transparent);
        PushStyleColor(ImGuiCol_ButtonHovered, transparent);
        PushStyleColor(ImGuiCol_ButtonActive, transparent);
        const bool is_open = BeginCombo(label, preview_value, flags);
        PopStyleColor(6);
        return is_open;
    }

    const char* NostalgiaComboItemsGetter(void* user_data, int idx)
    {
        return ((const char* const*)user_data)[idx];
    }

    float NostalgiaComboPopupMaxHeight(int items_count)
    {
        if (items_count <= 0)
            return FLT_MAX;
        const ImGuiStyle& style = GetStyle();
        return (GetFontSize() + style.ItemSpacing.y) * items_count
            - style.ItemSpacing.y + style.WindowPadding.y * 2.0f;
    }

    bool NostalgiaComboDef(const char* label, int* current_item, const char* (*getter)(void* user_data, int idx), void* user_data, int items_count, int popup_max_height_in_items)
    {
        auto* imguiLayer = Zeyrixon::Application::Get().GetImGuiLayer();
        if (!imguiLayer || !imguiLayer->IsNostalgiaEnabled())
            return Combo(label, current_item, getter, user_data, items_count, popup_max_height_in_items);

        ImGuiContext& g = *GImGui;

        // Call the getter to obtain the preview string which is a parameter to BeginCombo()
        const char* preview_value = NULL;
        if ((g.NextItemData.ItemFlagsSet | g.CurrentItemFlags) & ImGuiItemFlags_MixedValue)
            preview_value = "";
        else if (*current_item >= 0 && *current_item < items_count)
            preview_value = getter(user_data, *current_item);

        // The old Combo() API exposed "popup_max_height_in_items". The new more general BeginCombo() API doesn't have/need it, but we emulate it here.
        if (popup_max_height_in_items != -1 && !(g.NextWindowData.HasFlags & ImGuiNextWindowDataFlags_HasSizeConstraint))
            SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, NostalgiaComboPopupMaxHeight(popup_max_height_in_items)));

        const bool combo_open = NostalgiaBeginCombo(label, preview_value, ImGuiComboFlags_None);
        if (!combo_open)
            return false;

        // Display items
        bool value_changed = false;
        ImGuiListClipper clipper;
        clipper.Begin(items_count);
        clipper.IncludeItemByIndex(*current_item);
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
            {
                const char* item_text = getter(user_data, i);
                if (item_text == NULL)
                    item_text = "*Unknown item*";

                PushID(i);
                const bool item_selected = (i == *current_item);
                if (Selectable(item_text, item_selected) && *current_item != i)
                {
                    value_changed = true;
                    *current_item = i;
                }
                if (item_selected)
                    SetItemDefaultFocus();
                PopID();
            }

        EndCombo();
        if (value_changed)
            MarkItemEdited(g.LastItemData.ID);

        return value_changed;
    }

    bool NostalgiaCombo(const char* label, int* current_item, const char* const items[], int items_count, int height_in_items = -1)
    {
        return NostalgiaComboDef(label, current_item, NostalgiaComboItemsGetter,
            (void*)items, items_count, height_in_items);
    }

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

    bool XYZDragScalar(const char* label, ImGuiDataType data_type, void* p_data, float v_speed, const void* p_min, const void* p_max, const char* format, ImGuiSliderFlags flags)
    {
        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;

        ImGuiContext& g = *GImGui;
        const ImGuiStyle& style = g.Style;
        const ImGuiID id = window->GetID(label);
        const float w = CalcItemWidth();
        const ImU32 color_marker = (g.NextItemData.HasFlags & ImGuiNextItemDataFlags_HasColorMarker) ? g.NextItemData.ColorMarker : 0;

        const char* label_end = FindRenderedTextEnd(label);
        const ImVec2 label_size = CalcTextSize(label, label_end, false);
        const ImVec2 item_pos = window->DC.CursorPos;
        const float frame_height = label_size.y + style.FramePadding.y * 2.0f;
        const float component_label_width = label_size.x > 0.0f ? frame_height : 0.0f;
        const float label_gap = component_label_width > 0.0f ? style.ItemInnerSpacing.x : 0.0f;
        const ImRect frame_bb(ImVec2(item_pos.x + component_label_width + label_gap, item_pos.y),
            ImVec2(item_pos.x + component_label_width + label_gap + w, item_pos.y + frame_height));
        const ImRect total_bb(item_pos, frame_bb.Max);

        const bool temp_input_allowed = (flags & ImGuiSliderFlags_NoInput) == 0;
        ItemSize(total_bb, style.FramePadding.y);
        if (!ItemAdd(total_bb, id, &frame_bb, temp_input_allowed ? ImGuiItemFlags_Inputable : 0))
            return false;

        // Default format string when passing NULL
        if (format == NULL)
            format = DataTypeGetInfo(data_type)->PrintFmt;

        const bool hovered = ItemHoverable(frame_bb, id, g.LastItemData.ItemFlags);
        bool temp_input_is_active = temp_input_allowed && TempInputIsActive(id);
        if (!temp_input_is_active)
        {
            // Tabbing or Ctrl+Click on Drag turns it into an InputText
            const bool clicked = hovered && IsMouseClicked(0, ImGuiInputFlags_None, id);
            const bool double_clicked = (hovered && g.IO.MouseClickedCount[0] == 2 && TestKeyOwner(ImGuiKey_MouseLeft, id));
            const bool make_active = (clicked || double_clicked || g.NavActivateId == id);
            if (make_active && (clicked || double_clicked))
                SetKeyOwner(ImGuiKey_MouseLeft, id);
            if (make_active && temp_input_allowed)
                if ((clicked && g.IO.KeyCtrl) || double_clicked || (g.NavActivateId == id && (g.NavActivateFlags & ImGuiActivateFlags_PreferInput)))
                    temp_input_is_active = true;

            // (Optional) simple click (without moving) turns Drag into an InputText
            if (g.IO.ConfigDragClickToInputText && temp_input_allowed && !temp_input_is_active)
                if (g.ActiveId == id && hovered && g.IO.MouseReleased[0] && !IsMouseDragPastThreshold(0, g.IO.MouseDragThreshold * DRAG_MOUSE_THRESHOLD_FACTOR))
                {
                    g.NavActivateId = id;
                    g.NavActivateFlags = ImGuiActivateFlags_PreferInput;
                    temp_input_is_active = true;
                }

            // Store initial value (not used by main lib but available as a convenience but some mods e.g. to revert)
            if (make_active)
                memcpy(&g.ActiveIdValueOnActivation, p_data, DataTypeGetInfo(data_type)->Size);

            if (make_active && !temp_input_is_active)
            {
                SetActiveID(id, window);
                SetFocusID(id, window);
                FocusWindow(window);
                g.ActiveIdUsingNavDirMask = (1 << ImGuiDir_Left) | (1 << ImGuiDir_Right);
            }
        }

        if (temp_input_is_active)
        {
            const bool clamp_enabled = TempInputIsClampEnabled(flags, data_type, p_min, p_max);
            return TempInputScalar(frame_bb, id, label, data_type, p_data, format, clamp_enabled ? p_min : NULL, clamp_enabled ? p_max : NULL);
        }

        // Draw frame
        const ImU32 frame_col = GetColorU32(g.ActiveId == id ? ImGuiCol_FrameBgActive : hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg);
        RenderNavCursor(frame_bb, id);
        RenderFrame(frame_bb.Min, frame_bb.Max, frame_col, false, style.FrameRounding);
        RenderFrameBorder(frame_bb.Min, frame_bb.Max, g.Style.FrameRounding);

        // Drag behavior
        const bool value_changed = DragBehavior(id, data_type, p_data, v_speed, p_min, p_max, format, flags);
        if (value_changed)
            MarkItemEdited(id);


        // Display value using user-provided display format so user can add prefix/suffix/decorations to the value.
        const bool is_mixed = (g.LastItemData.ItemFlags & ImGuiItemFlags_MixedValue) != 0;
        char value_buf[64];
        const char* value_buf_end = value_buf + DataTypeFormatString(value_buf, IM_COUNTOF(value_buf), data_type, p_data, (is_mixed && g.MixedValueLabel != NULL) ? g.MixedValueLabel : format);
        if (g.LogEnabled)
            LogSetNextTextDecoration("{", "}");
        if (is_mixed)
            PushStyleColor(ImGuiCol_Text, g.Style.Colors[ImGuiCol_TextMixedValue]);
        RenderTextClipped(frame_bb.Min, frame_bb.Max, value_buf, value_buf_end, NULL, ImVec2(0.5f, 0.5f));
        if (is_mixed)
            PopStyleColor();

        if (label_size.x > 0.0f)
        {
            const ImVec2 label_min(item_pos.x, item_pos.y);
            const ImVec2 label_max(label_min.x + component_label_width, item_pos.y + frame_height);
            const ImU32 label_color = color_marker != 0 ? GetColorU32(color_marker) : GetColorU32(ImGuiCol_Text);
            window->DrawList->AddRectFilled(label_min, label_max, label_color);
            if (color_marker != 0)
                PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            RenderTextClipped(label_min, label_max, label, label_end, &label_size, ImVec2(0.5f, 0.5f));
            if (color_marker != 0)
                PopStyleColor();
        }

        IMGUI_TEST_ENGINE_ITEM_INFO(id, label, g.LastItemData.StatusFlags | (temp_input_allowed ? ImGuiItemStatusFlags_Inputable : 0));
        return value_changed;
    }

    bool XYZDragScalarN(const char* label, ImGuiDataType data_type, void* p_data, int components, float v_speed, const void* p_min, const void* p_max, const char* format, ImGuiSliderFlags flags)
    {
        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;

        ImGuiContext& g = *GImGui;
        bool value_changed = false;
        BeginGroup();
        PushID(label);
        PushMultiItemsWidths(components, CalcItemWidth());
        size_t type_size = GDataTypeInfo[data_type].Size;
        for (int i = 0; i < components; i++)
        {
            PushID(i);
            if (i > 0)
                SameLine(0, g.Style.ItemInnerSpacing.x);
            if (i < IM_ARRAYSIZE(GDefaultRgbaColorMarkers))
                SetNextItemColorMarker(GDefaultRgbaColorMarkers[i]);

            const char* label;
            switch (i)
            {
                case 0:
                    label = "X";
                    break;
                case 1:
                    label = "Y";
                    break;
                case 2:
                    label = "Z";
                    break;
                case 3:
                    label = "W";
                    break;
            }
            value_changed |= XYZDragScalar(label, data_type, p_data, v_speed, p_min, p_max, format, flags);
            PopID();
            PopItemWidth();
            p_data = (void*)((char*)p_data + type_size);
        }
        PopID();

        const char* label_end = FindRenderedTextEnd(label);
        if (label != label_end)
        {
            SameLine(0, g.Style.ItemInnerSpacing.x);
            TextEx(label, label_end);
        }

        EndGroup();
        return value_changed;
    }

    bool XYZDragFloat3(const char* label, float v[3], float v_speed = 1.f, float v_min = 0.0f, float v_max = 0.0f, const char* format = "%.3f", ImGuiSliderFlags flags = 0)
    {
        return XYZDragScalarN(label, ImGuiDataType_Float, v, 3, v_speed, &v_min, &v_max, format, flags);
    }
}

namespace
{
    // Splits `directory`'s immediate children into sorted dirs/files lists.
    void ListDirectoryContents(const fs::path& directory,
        std::vector<fs::directory_entry>& outDirs,
        std::vector<fs::directory_entry>& outFiles)
    {
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(directory, fs::directory_options::skip_permission_denied, ec))
        {
            if (entry.is_directory())
                outDirs.push_back(entry);
            else
                outFiles.push_back(entry);
        }

        auto byName = [](const fs::directory_entry& a, const fs::directory_entry& b)
        {
            return a.path().filename().string() < b.path().filename().string();
        };
        std::sort(outDirs.begin(), outDirs.end(), byName);
        std::sort(outFiles.begin(), outFiles.end(), byName);
    }

    /* "Edit Collider in Viewport" in the Collider inspector. It lives here, not in EditorLayer, because the
       inspector lambdas are free functions with no access to the layer. Only one entity is selected at a
       time, so one flag is enough. While it is on, the move/rotate/scale gizmo is hidden (both want the
       mouse) and the collider's resize handles are shown instead. */
    bool g_EditCollider = false;
    int g_EditColliderSlot = 0;   // which of the collider's slots the handles resize

    // True while the viewport handles are editing a slot of THIS entity's collider (and that slot exists).
    bool EditingColliderSlot(Zeyrixon::Entity entity)
    {
        return g_EditCollider && entity && entity.HasComponent<Zeyrixon::ColliderComponent>()
            && g_EditColliderSlot >= 0
            && g_EditColliderSlot < static_cast<int>(entity.GetComponent<Zeyrixon::ColliderComponent>().Slots.size());
    }

    /* The bounding box, in the mesh's own space, of one submesh; or of the whole mesh when submeshIndex is -1
       (or isn't a submesh of this mesh). A submesh is just a range of the index buffer, so this walks that
       range and takes the extremes of the vertices it uses. For skinned glTF parts this is the rest pose. */
    void GetSubmeshBounds(const Zeyrixon::Mesh& mesh, int submeshIndex, glm::vec3& boundsMin, glm::vec3& boundsMax)
    {
        boundsMin = mesh.GetBoundsMin();
        boundsMax = mesh.GetBoundsMax();

        const auto& submeshes = mesh.GetSubmeshes();
        if (submeshIndex < 0 || submeshIndex >= static_cast<int>(submeshes.size()))
            return;

        const auto& vertices = mesh.GetVerticies();
        const auto& indices = mesh.GetIndices();
        const Zeyrixon::Submesh& submesh = submeshes[submeshIndex];

        glm::vec3 lo(std::numeric_limits<float>::max());
        glm::vec3 hi(std::numeric_limits<float>::lowest());
        bool any = false;
        for (size_t i = submesh.IndexOffset; i < static_cast<size_t>(submesh.IndexOffset) + submesh.IndexCount && i < indices.size(); ++i)
        {
            if (indices[i] >= vertices.size())
                continue;

            lo = glm::min(lo, vertices[indices[i]].Position);
            hi = glm::max(hi, vertices[indices[i]].Position);
            any = true;
        }

        if (any)   // an empty submesh keeps the whole-mesh box rather than a nonsense one
        {
            boundsMin = lo;
            boundsMax = hi;
        }
    }

    // Moves and sizes one slot so its shape wraps the given box (in the entity's own space).
    void FitSlotToBounds(Zeyrixon::ColliderSlot& slot, const glm::vec3& boundsMin, const glm::vec3& boundsMax)
    {
        constexpr float minSize = 0.01f;
        const glm::vec3 center = (boundsMin + boundsMax) * 0.5f;
        const glm::vec3 half = (boundsMax - boundsMin) * 0.5f;

        slot.Offset = center;
        switch (slot.Shape)
        {
            case Zeyrixon::ColliderShape::Box:
                slot.HalfExtents = glm::max(half, glm::vec3(minSize));
                break;
            case Zeyrixon::ColliderShape::Sphere:
                slot.Radius = std::max({ half.x, half.y, half.z, minSize });
                break;
            case Zeyrixon::ColliderShape::Capsule:
                slot.Radius = std::max({ half.x, half.z, minSize });
                slot.Height = std::max(half.y * 2.0f, slot.Radius * 2.0f);
                break;
        }
    }

    bool DeleteKeyPressed()
    {
        return ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)
            && !ImGui::GetIO().WantTextInput
            && ImGui::IsKeyPressed(ImGuiKey_Delete, false);
    }

    const char* k_LogLevelNames[] = { "Trace", "Info", "Warning", "Error", "Critical" };
    const spdlog::level::level_enum k_LogLevelValues[] = {
        spdlog::level::trace, spdlog::level::info, spdlog::level::warn,
        spdlog::level::err, spdlog::level::critical
    };

    ImVec4 LogLevelColor(spdlog::level::level_enum level)
    {
        switch (level)
        {
            case spdlog::level::trace:
            case spdlog::level::debug:    return ImVec4(0.55f, 0.55f, 0.55f, 1.0f);
            case spdlog::level::warn:     return ImVec4(1.0f, 0.85f, 0.3f, 1.0f);
            case spdlog::level::err:      return ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
            case spdlog::level::critical: return ImVec4(1.0f, 0.15f, 0.55f, 1.0f);
            default:                      return ImGui::GetStyleColorVec4(ImGuiCol_Text);
        }
    }

    void SetInspector(const char* name, std::function<void(Zeyrixon::Entity)> draw)
    {
        if (auto* info = Zeyrixon::ComponentRegistry::Get().Find(name))
            info->DrawInspector = std::move(draw);
    }

    // One row of the material inspector: an editable path (applied on Enter), Browse and Clear.
    void DrawTextureSlot(const char* label, std::string& path)
    {
        ImGui::PushID(label);

        char buffer[512]{};
        std::strncpy(buffer, path.c_str(), sizeof(buffer) - 1);
        if (ImGui::InputText(label, buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue))
            path = buffer;

        if (ImGui::NostalgiaButton("Browse..."))
        {
            const char* filterPatterns[3] = { "*.png", "*.jpg", "*.jpeg" };
            const char* chosen = tinyfd_openFileDialog("Choose a texture", nullptr, 3, filterPatterns, "Images", 0);
            if (chosen)
                path = chosen;
        }

        ImGui::SameLine();
        if (ImGui::NostalgiaButton("Clear"))
            path.clear();

        ImGui::PopID();
    }

    void RegisterComponentInspectors()
    {
        SetInspector("Tag", [](Zeyrixon::Entity entity)
        {
            auto& tag = entity.GetComponent<Zeyrixon::TagComponent>().Tag;

            char buffer[256]{};
            std::strncpy(buffer, tag.c_str(), sizeof(buffer) - 1);
            if (ImGui::InputText("Name", buffer, sizeof(buffer)))
                tag = buffer;
        });

        SetInspector("Transform", [](Zeyrixon::Entity entity)
        {
            auto& transform = entity.GetComponent<Zeyrixon::TransformComponent>();

            ImGui::XYZDragFloat3("Position", &transform.Position.x, 0.1f);

            // Stored in radians, edited in degrees.
            glm::vec3 rotationDegrees = glm::degrees(transform.Rotation);
            if (ImGui::XYZDragFloat3("Rotation", &rotationDegrees.x, 0.5f))
                transform.Rotation = glm::radians(rotationDegrees);

            ImGui::XYZDragFloat3("Scale", &transform.Scale.x, 0.1f);
        });

        SetInspector("Camera", [](Zeyrixon::Entity entity)
        {
            auto& camera = entity.GetComponent<Zeyrixon::CameraComponent>();

            ImGui::NostalgiaCheckbox("Primary", &camera.Primary);
            ImGui::NostalgiaCheckbox("Orthographic", &camera.Orthographic);

            if (camera.Orthographic)
                ImGui::DragFloat("Size", &camera.OrthographicSize, 0.05f, 0.1f, 1000.f);
            else
                ImGui::DragFloat("FOV", &camera.FOV, 0.1f, 1.0f, 179.0f);

            ImGui::DragFloat("Near", &camera.Near, 0.01f, 0.001f, 100.0f);
            ImGui::DragFloat("Far", &camera.Far, 1.0f, 1.0f, 100000.0f);
        });

        SetInspector("Light", [](Zeyrixon::Entity entity)
        {
            auto& light = entity.GetComponent<Zeyrixon::LightComponent>();

            const char* typeNames[] = { "Directional", "Point", "Spot" };
            int type = static_cast<int>(light.Type);
            if (ImGui::NostalgiaCombo("Type", &type, typeNames, IM_ARRAYSIZE(typeNames)))
                light.Type = static_cast<Zeyrixon::LightType>(type);

            ImGui::ColorEdit3("Color", &light.Color.x);
            ImGui::DragFloat("Intensity", &light.Intensity, 0.1f, 0.0f, 1000.0f);

            // A directional light has no position and never fades, so range only matters for the others.
            if (light.Type != Zeyrixon::LightType::Directional)
                ImGui::DragFloat("Range", &light.Range, 0.1f, 0.01f, 10000.0f);

            if (light.Type == Zeyrixon::LightType::Spot)
            {
                // Inner can never be wider than outer, so each drag clamps against the other.
                ImGui::DragFloat("Outer Angle", &light.OuterConeAngle, 0.2f, 1.0f, 89.0f, "%.1f deg");
                if (ImGui::DragFloat("Inner Angle", &light.InnerConeAngle, 0.2f, 0.0f, 89.0f, "%.1f deg"))
                    light.InnerConeAngle = std::min(light.InnerConeAngle, light.OuterConeAngle);
                light.InnerConeAngle = std::min(light.InnerConeAngle, light.OuterConeAngle);
            }

            if (light.Type != Zeyrixon::LightType::Point)
                ImGui::TextDisabled("Shines along the entity's -Z axis (rotate it to aim).");

            if (light.Type == Zeyrixon::LightType::Directional)
            {
                ImGui::SeparatorText("Shadows");
                ImGui::NostalgiaCheckbox("Cast Shadows", &light.CastShadows);
                if (light.CastShadows)
                {
                    ImGui::DragFloat("Shadow Distance", &light.ShadowDistance, 0.5f, 1.0f, 1000.0f);
                    ImGui::DragFloat("Depth Bias", &light.ShadowBias, 0.005f, 0.0f, 2.0f, "%.3f");
                    ImGui::DragFloat("Normal Bias", &light.ShadowNormalBias, 0.05f, 0.0f, 10.0f, "%.2f");
                    ImGui::TextDisabled("Only the first shadow-casting directional light is used.");
                }
            }
            else
                ImGui::TextDisabled("Shadows: directional lights only for now.");
        });

        SetInspector("Collider", [](Zeyrixon::Entity entity)
        {
            auto& collider = entity.GetComponent<Zeyrixon::ColliderComponent>();

            // The mesh, if the entity has one: "Fit to Mesh" and "One Slot per Submesh" read its bounds.
            std::shared_ptr<Zeyrixon::Mesh> mesh;
            if (entity.HasComponent<Zeyrixon::MeshComponent>())
                mesh = Zeyrixon::MeshLibrary::Get(entity.GetComponent<Zeyrixon::MeshComponent>().MeshPath);
            const int submeshCount = mesh ? static_cast<int>(mesh->GetSubmeshes().size()) : 0;

            constexpr float minSize = 0.01f;

            int removeIndex = -1;
            for (int i = 0; i < static_cast<int>(collider.Slots.size()); ++i)
            {
                auto& slot = collider.Slots[i];

                // Without this, every slot's "Shape" combo, "Fit to Mesh" button, ... would share one ImGui ID.
                ImGui::PushID(i);

                std::string label = "Slot " + std::to_string(i);
                if (!slot.Name.empty())
                    label += " - " + slot.Name;

                if (ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
                {
                    char name[64];
                    std::snprintf(name, sizeof(name), "%s", slot.Name.c_str());
                    if (ImGui::InputText("Name", name, sizeof(name)))
                        slot.Name = name;

                    const char* shapeNames[] = { "Box", "Sphere", "Capsule" };
                    int shape = static_cast<int>(slot.Shape);
                    if (ImGui::NostalgiaCombo("Shape", &shape, shapeNames, IM_ARRAYSIZE(shapeNames)))
                        slot.Shape = static_cast<Zeyrixon::ColliderShape>(shape);

                    ImGui::XYZDragFloat3("Center", &slot.Offset.x, 0.05f);

                    switch (slot.Shape)
                    {
                        case Zeyrixon::ColliderShape::Box:
                            ImGui::XYZDragFloat3("Half Extents", &slot.HalfExtents.x, 0.05f, minSize, 10000.0f);
                            break;

                        case Zeyrixon::ColliderShape::Sphere:
                            ImGui::DragFloat("Radius", &slot.Radius, 0.05f, minSize, 10000.0f);
                            break;

                        case Zeyrixon::ColliderShape::Capsule:
                            ImGui::DragFloat("Radius", &slot.Radius, 0.05f, minSize, 10000.0f);
                            ImGui::DragFloat("Height", &slot.Height, 0.05f, minSize, 10000.0f);
                            break;
                    }

                    // A capsule can't be shorter than the two caps stacked on each other.
                    if (slot.Shape == Zeyrixon::ColliderShape::Capsule)
                        slot.Height = std::max(slot.Height, 2.0f * slot.Radius);

                    // Which part of the mesh "Fit to Mesh" wraps. Physics itself never reads this.
                    ImGui::DragInt("Submesh Index", &slot.SubmeshIndex, 0.1f, -1, std::max(0, submeshCount - 1));
                    if (slot.SubmeshIndex < 0)
                        ImGui::TextDisabled("Fit to Mesh wraps the whole mesh");
                    else if (slot.SubmeshIndex < submeshCount)
                        ImGui::TextDisabled("Fit to Mesh wraps: %s", mesh->GetSubmeshes()[slot.SubmeshIndex].MaterialName.empty()
                                            ? "(unnamed)" : mesh->GetSubmeshes()[slot.SubmeshIndex].MaterialName.c_str());

                    if (mesh && ImGui::NostalgiaButton("Fit to Mesh"))
                    {
                        glm::vec3 boundsMin, boundsMax;
                        GetSubmeshBounds(*mesh, slot.SubmeshIndex, boundsMin, boundsMax);
                        FitSlotToBounds(slot, boundsMin, boundsMax);
                    }

                    // Only one slot at a time has handles, so ticking this on one slot moves them from another.
                    bool editing = g_EditCollider && g_EditColliderSlot == i;
                    if (ImGui::NostalgiaCheckbox("Edit in Viewport", &editing))
                    {
                        g_EditCollider = editing;
                        g_EditColliderSlot = i;
                    }

                    if (collider.Slots.size() > 1 && ImGui::NostalgiaButton("Remove Slot"))
                        removeIndex = i;   // erased after the loop, so the vector isn't changed mid-iteration

                    ImGui::TreePop();
                }

                ImGui::PopID();
            }

            if (removeIndex >= 0)
            {
                collider.Slots.erase(collider.Slots.begin() + removeIndex);

                // Keep the viewport handles on the same shape, or stop if that shape is the one that went.
                if (g_EditColliderSlot == removeIndex)
                    g_EditCollider = false;
                else if (g_EditColliderSlot > removeIndex)
                    --g_EditColliderSlot;
            }

            ImGui::Separator();
            if (ImGui::NostalgiaButton("Add Slot"))
            {
                Zeyrixon::ColliderSlot slot;
                slot.SubmeshIndex = static_cast<int>(collider.Slots.size()) < submeshCount
                    ? static_cast<int>(collider.Slots.size()) : -1;
                collider.Slots.push_back(slot);
            }

            // The collider equivalent of "Load from .mtl": one box around each part of the mesh.
            if (submeshCount > 1)
            {
                ImGui::SameLine();
                if (ImGui::NostalgiaButton("One Slot per Submesh"))
                {
                    collider.Slots.clear();
                    for (int i = 0; i < submeshCount; ++i)
                    {
                        Zeyrixon::ColliderSlot slot;
                        slot.Name = mesh->GetSubmeshes()[i].MaterialName;
                        slot.SubmeshIndex = i;

                        glm::vec3 boundsMin, boundsMax;
                        GetSubmeshBounds(*mesh, i, boundsMin, boundsMax);
                        FitSlotToBounds(slot, boundsMin, boundsMax);
                        collider.Slots.push_back(slot);
                    }
                    g_EditCollider = false;   // the slot the handles pointed at is gone
                }
            }

            // Sizes are in the entity's own space; the entity's Scale is applied on top.
            ImGui::TextDisabled("Sizes are multiplied by the entity's Scale. Several slots move as one body.");
        });

        SetInspector("RigidBody", [](Zeyrixon::Entity entity)
        {
            auto& body = entity.GetComponent<Zeyrixon::RigidBodyComponent>();

            const char* typeNames[] = { "Static", "Dynamic", "Kinematic" };
            int type = static_cast<int>(body.Type);
            if (ImGui::NostalgiaCombo("Type", &type, typeNames, IM_ARRAYSIZE(typeNames)))
                body.Type = static_cast<Zeyrixon::BodyType>(type);

            if (body.Type == Zeyrixon::BodyType::Dynamic)
            {
                ImGui::DragFloat("Mass", &body.Mass, 0.05f, 0.001f, 100000.0f);
                ImGui::SliderFloat("Friction", &body.Friction, 0.0f, 1.0f);
                ImGui::SliderFloat("Bounciness", &body.Restitution, 0.0f, 1.0f);
                ImGui::SliderFloat("Linear Damping", &body.LinearDamping, 0.0f, 1.0f);
                ImGui::SliderFloat("Angular Damping", &body.AngularDamping, 0.0f, 1.0f);
                ImGui::NostalgiaCheckbox("Use Gravity", &body.UseGravity);
                ImGui::NostalgiaCheckbox("Freeze Rotation", &body.FixedRotation);
            }
            else if (body.Type == Zeyrixon::BodyType::Kinematic)
                ImGui::TextDisabled("Moved by scripts / animation; pushes dynamic bodies.");
            else
                ImGui::TextDisabled("Never moves.");

            if (!entity.HasComponent<Zeyrixon::ColliderComponent>())
                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Needs a Collider component to do anything.");
        });

        SetInspector("Mesh", [](Zeyrixon::Entity entity)
        {
            Zeyrixon::MeshComponent& mesh = entity.GetComponent<Zeyrixon::MeshComponent>();

            std::vector<std::string> submeshNames;

            char buffer[512]{};
            std::strncpy(buffer, mesh.MeshPath.c_str(), sizeof(buffer) - 1);
            if (ImGui::InputText("Path", buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue))
                mesh.MeshPath = buffer;

            if (ImGui::NostalgiaButton("Cube"))
            {
                mesh.MeshPath = "builtin:cube";
                if (entity.HasComponent<Zeyrixon::MaterialComponent>())
                {
                    Zeyrixon::MaterialComponent material = entity.GetComponent<Zeyrixon::MaterialComponent>();
                    if (auto meshString = Zeyrixon::MeshLibrary::Get(mesh.MeshPath))
                        for (const auto& submesh : meshString->GetSubmeshes())
                            submeshNames.push_back(submesh.MaterialName);
                    material.ApplyMTL(std::string(Z_ENGINE_BUILD_PATH) + "/Models/Cube/cube.mtl", submeshNames);
                }
            }
            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Sphere"))
            {
                mesh.MeshPath = "builtin:sphere";
                if (entity.HasComponent<Zeyrixon::MaterialComponent>())
                {
                    Zeyrixon::MaterialComponent material = entity.GetComponent<Zeyrixon::MaterialComponent>();
                    if (auto meshString = Zeyrixon::MeshLibrary::Get(mesh.MeshPath))
                        for (const auto& submesh : meshString->GetSubmeshes())
                            submeshNames.push_back(submesh.MaterialName);   
                    material.ApplyMTL(std::string(Z_ENGINE_BUILD_PATH) + "/Models/Sphere/sphere.mtl", submeshNames);
                }
            }
            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Cylinder"))
            {
                mesh.MeshPath = "builtin:cylinder";
                if (entity.HasComponent<Zeyrixon::MaterialComponent>())
                {
                    Zeyrixon::MaterialComponent material = entity.GetComponent<Zeyrixon::MaterialComponent>();
                    if (auto meshString = Zeyrixon::MeshLibrary::Get(mesh.MeshPath))
                        for (const auto& submesh : meshString->GetSubmeshes())
                            submeshNames.push_back(submesh.MaterialName);
                    material.ApplyMTL(std::string(Z_ENGINE_BUILD_PATH) + "/Models/Cylinder/Cylinder.mtl", submeshNames);
                }
            }
            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Camera"))
            {
                mesh.MeshPath = "builtin:camera";
                if (entity.HasComponent<Zeyrixon::MaterialComponent>())
                {
                    Zeyrixon::MaterialComponent material = entity.GetComponent<Zeyrixon::MaterialComponent>();
                    if (auto meshString = Zeyrixon::MeshLibrary::Get(mesh.MeshPath))
                        for (const auto& submesh : meshString->GetSubmeshes())
                            submeshNames.push_back(submesh.MaterialName);
                    material.ApplyMTL(std::string(Z_ENGINE_BUILD_PATH) + "/Models/Camera/Camera.mtl", submeshNames);
                }
            }

            ImGui::NewLine();
            if (ImGui::NostalgiaButton("Browse..."))
            {
                const char* filterPatterns[3] = { "*.obj", "*.gltf", "*.glb" };
                const char* chosen = tinyfd_openFileDialog("Choose a mesh", nullptr, 3, filterPatterns, "3D models (OBJ, glTF)", 0);
                if (chosen)
                    mesh.MeshPath = chosen;
            }
        });

        SetInspector("Animation", [](Zeyrixon::Entity entity)
        {
            auto& animation = entity.GetComponent<Zeyrixon::AnimationComponent>();

            // The clips come from the mesh on the same entity; only glTF files carry any.
            std::shared_ptr<Zeyrixon::Mesh> mesh;
            if (entity.HasComponent<Zeyrixon::MeshComponent>())
                mesh = Zeyrixon::MeshLibrary::Get(entity.GetComponent<Zeyrixon::MeshComponent>().MeshPath);

            const Zeyrixon::ModelData* model = mesh ? mesh->GetModel().get() : nullptr;
            if (!model || model->Animations.empty())
            {
                ImGui::TextDisabled("Needs a Mesh component with a .gltf / .glb that has animations.");
                return;
            }

            const int clipCount = static_cast<int>(model->Animations.size());
            auto clipLabel = [&](int index)
            {
                return model->Animations[index].Name.empty() ? "Animation " + std::to_string(index) : model->Animations[index].Name;
            };

            const bool validClip = animation.ClipIndex >= 0 && animation.ClipIndex < clipCount;
            if (ImGui::NostalgiaBeginCombo("Clip", validClip ? clipLabel(animation.ClipIndex).c_str() : "(none - rest pose)"))
            {
                if (ImGui::Selectable("(none - rest pose)", !validClip))
                    animation.ClipIndex = -1;

                for (int i = 0; i < clipCount; ++i)
                {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(clipLabel(i).c_str(), animation.ClipIndex == i))
                        animation.ClipIndex = i;
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            ImGui::DragFloat("Speed", &animation.Speed, 0.01f, -10.0f, 10.0f);
            ImGui::NostalgiaCheckbox("Loop", &animation.Loop);
            ImGui::SameLine();
            ImGui::NostalgiaCheckbox("Play On Start", &animation.PlayOnStart);

            // Drag to preview any moment of the clip without pressing Play.
            if (validClip)
            {
                const float duration = model->Animations[animation.ClipIndex].Duration;
                ImGui::SliderFloat("Time", &animation.Time, 0.0f, duration > 0.0f ? duration : 1.0f, "%.2f s");
                ImGui::TextDisabled("Length: %.2f s", duration);
            }
        });

        SetInspector("Sprite", [](Zeyrixon::Entity entity)
        {
            auto& sprite = entity.GetComponent<Zeyrixon::SpriteComponent>();

            DrawTextureSlot("Texture", sprite.TexturePath);

            ImGui::ColorEdit4("Color", &sprite.Color.x);
            ImGui::DragFloat("Pixels Per Unit", &sprite.PixelsPerUnit, 1.0f, 1.0f, 10000.0f);
            ImGui::DragInt("Sorting Order", &sprite.SortingOrder);

            ImGui::NostalgiaCheckbox("Flip X", &sprite.FlipX);
            ImGui::SameLine();
            ImGui::NostalgiaCheckbox("Flip Y", &sprite.FlipY);
            ImGui::SameLine();
            ImGui::NostalgiaCheckbox("Pixel Art", &sprite.PixelArt);
        });

        SetInspector("Script", [](Zeyrixon::Entity entity)
        {
            auto& script = entity.GetComponent<Zeyrixon::ScriptComponent>();

            char pathBuffer[512]{};
            std::strncpy(pathBuffer, script.ScriptPath.c_str(), sizeof(pathBuffer) - 1);
            if (ImGui::InputText("Path", pathBuffer, sizeof(pathBuffer)))
                script.ScriptPath = pathBuffer;

            if (ImGui::NostalgiaButton("Browse..."))
            {
                const char* filterPatterns[1] = { "*.as" };
                const char* chosen = tinyfd_openFileDialog("Choose a script", nullptr, 1, filterPatterns, "AngelScript", 0);
                if (chosen)
                {
                    // Store it relative to the project's Assets folder when it is inside it,
                    // so the project still works if the folder is moved.
                    namespace fs = std::filesystem;
                    std::error_code ec;
                    fs::path relative = fs::relative(chosen, Zeyrixon::ScriptEngine::GetAssetRoot(), ec);
                    const bool inside = !ec && !relative.empty() && *relative.begin() != "..";
                    script.ScriptPath = inside ? relative.generic_string() : std::string(chosen);
                }
            }

            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Clear"))
                script.ScriptPath.clear();

            char classBuffer[128]{};
            std::strncpy(classBuffer, script.ClassName.c_str(), sizeof(classBuffer) - 1);
            if (ImGui::InputText("Class", classBuffer, sizeof(classBuffer)))
                script.ClassName = classBuffer;

            ImGui::TextDisabled("Class empty = same name as the file.");
            if (!script.ScriptPath.empty())
            {
                const auto& fields = Zeyrixon::ScriptEngine::GetEditorFields(script);
                if (!fields.empty())
                {
                    ImGui::SeparatorText("Script Properties");
                    for (const auto& field : fields)
                    {
                        ImGui::PushID(field.Name.c_str());
                        auto found = script.ExposedFields.find(field.Name);
                        const std::string current = found == script.ExposedFields.end() ? field.DefaultValue : found->second;
                        bool changed = false;
                        if (field.Type == "bool")
                        {
                            bool value = current == "true" || current == "1";
                            changed = ImGui::NostalgiaCheckbox(field.Label.c_str(), &value);
                            if (changed) script.ExposedFields[field.Name] = value ? "true" : "false";
                        }
                        else if (field.Type == "int" || field.Type == "uint")
                        {
                            int value = 0; try { value = std::stoi(current); } catch (...) {}
                            changed = ImGui::DragInt(field.Label.c_str(), &value, 1.f);
                            if (changed) script.ExposedFields[field.Name] = std::to_string(value);
                        }
                        else if (field.Type == "float")
                        {
                            float value = 0.f; try { value = std::stof(current); } catch (...) {}
                            changed = ImGui::DragFloat(field.Label.c_str(), &value, 0.05f);
                            if (changed) script.ExposedFields[field.Name] = std::to_string(value);
                        }
                        else if (field.Type == "double")
                        {
                            double value = 0.0; try { value = std::stod(current); } catch (...) {}
                            changed = ImGui::DragScalar(field.Label.c_str(), ImGuiDataType_Double, &value, 0.05f);
                            if (changed) script.ExposedFields[field.Name] = std::to_string(value);
                        }
                        else if (field.Type == "string")
                        {
                            char value[512]{}; std::strncpy(value, current.c_str(), sizeof(value) - 1);
                            changed = ImGui::InputText(field.Label.c_str(), value, sizeof(value));
                            if (changed) script.ExposedFields[field.Name] = value;
                        }
                        else if (field.Type == "Vec3")
                        {
                            glm::vec3 value(0.f); std::istringstream in(current); char a = 0, b = 0;
                            in >> value.x >> a >> value.y >> b >> value.z;
                            changed = ImGui::XYZDragFloat3(field.Label.c_str(), &value.x, 0.05f);
                            if (changed)
                            {
                                std::ostringstream out; out << value.x << ',' << value.y << ',' << value.z;
                                script.ExposedFields[field.Name] = out.str();
                            }
                        }
                        ImGui::PopID();
                    }
                }
            }
        });

        SetInspector("Audio Source", [](Zeyrixon::Entity entity)
        {
            auto& audio = entity.GetComponent<Zeyrixon::AudioSourceComponent>();
            char pathBuffer[512]{};
            std::strncpy(pathBuffer, audio.AudioPath.c_str(), sizeof(pathBuffer) - 1);
            if (ImGui::InputText("Audio File", pathBuffer, sizeof(pathBuffer)))
                audio.AudioPath = pathBuffer;
            if (ImGui::NostalgiaButton("Browse Audio..."))
            {
                const char* patterns[] = { "*.wav", "*.mp3", "*.flac", "*.ogg" };
                const char* chosen = tinyfd_openFileDialog("Choose audio", nullptr, 4, patterns, "Audio", 0);
                if (chosen)
                {
                    std::error_code ec;
                    const fs::path relative = fs::relative(chosen, Zeyrixon::ScriptEngine::GetAssetRoot(), ec);
                    audio.AudioPath = !ec && !relative.empty() && *relative.begin() != ".."
                        ? relative.generic_string() : std::string(chosen);
                }
            }
            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Clear Audio")) audio.AudioPath.clear();
            ImGui::DragFloat("Volume", &audio.Volume, 0.01f, 0.0f, 4.0f);
            ImGui::DragFloat("Pitch", &audio.Pitch, 0.01f, 0.01f, 4.0f);
            ImGui::NostalgiaCheckbox("Looping", &audio.Looping);
            ImGui::NostalgiaCheckbox("Play On Start", &audio.PlayOnStart);
            ImGui::NostalgiaCheckbox("Spatial 3D", &audio.Spatial);
            if (audio.Spatial)
            {
                ImGui::DragFloat("Min Distance", &audio.MinDistance, 0.1f, 0.0f, 10000.0f);
                ImGui::DragFloat("Max Distance", &audio.MaxDistance, 0.1f, 0.01f, 10000.0f);
                audio.MaxDistance = std::max(audio.MinDistance, audio.MaxDistance);
            }
            ImGui::TextDisabled("3D audio follows this entity; the primary camera is the listener.");
        });

        SetInspector("Material", [](Zeyrixon::Entity entity)
        {
            auto& material = entity.GetComponent<Zeyrixon::MaterialComponent>();

            // The names of the mesh's submeshes (index = position): shown as a hint, and
            // matched against by "Load from .mtl".
            std::vector<std::string> submeshNames;
            if (entity.HasComponent<Zeyrixon::MeshComponent>())
            {
                const auto& meshComponent = entity.GetComponent<Zeyrixon::MeshComponent>();
                if (auto mesh = Zeyrixon::MeshLibrary::Get(meshComponent.MeshPath))
                    for (const auto& submesh : mesh->GetSubmeshes())
                        submeshNames.push_back(submesh.MaterialName);
            }

            int removeIndex = -1;
            for (int i = 0; i < static_cast<int>(material.Slots.size()); ++i)
            {
                auto& slot = material.Slots[i];

                // ImGui builds widget IDs from labels plus the ID stack. Without this, every
                // slot's "Browse..." and "Clear" buttons would share IDs with the other slots'.
                ImGui::PushID(i);

                std::string label = "Slot " + std::to_string(i);
                if (!slot.Name.empty())
                    label += " - " + slot.Name;

                if (ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
                {
                    ImGui::DragInt("Submesh Index", &slot.SubmeshIndex, 0.1f, -1,
                                   std::max(0, static_cast<int>(submeshNames.size()) - 1));

                    if (slot.SubmeshIndex < 0)
                        ImGui::TextDisabled("Affects every submesh without its own slot");
                    else if (slot.SubmeshIndex < static_cast<int>(submeshNames.size()))
                        ImGui::TextDisabled("Affects: %s", submeshNames[slot.SubmeshIndex].empty()
                                            ? "(unnamed)" : submeshNames[slot.SubmeshIndex].c_str());
                    else
                        ImGui::TextDisabled("The mesh has no submesh with this index");

                    ImGui::ColorEdit3("Albedo", &slot.Albedo.x);
                    ImGui::SliderFloat("Metallic", &slot.Metallic, 0.0f, 1.0f);
                    ImGui::SliderFloat("Roughness", &slot.Roughness, 0.0f, 1.0f);
                    ImGui::SliderFloat("AO", &slot.AO, 0.0f, 1.0f);

                    ImGui::SeparatorText("Maps (replace the values above)");
                    DrawTextureSlot("Albedo Map", slot.AlbedoMap);
                    DrawTextureSlot("Normal Map", slot.NormalMap);
                    DrawTextureSlot("Roughness Map", slot.RoughnessMap);
                    DrawTextureSlot("Metallic Map", slot.MetallicMap);
                    DrawTextureSlot("AO Map", slot.AOMap);
                    ImGui::NostalgiaCheckbox("Roughness map is packed (glTF)", &slot.PackedMetallicRoughness);
                    if (slot.PackedMetallicRoughness)
                        ImGui::TextDisabled("Roughness = G, Metallic = B of the Roughness Map; the sliders scale them. Metallic Map is ignored.");

                    if (material.Slots.size() > 1 && ImGui::NostalgiaButton("Remove Slot"))
                        removeIndex = i;   // erased after the loop, so the vector isn't changed mid-iteration

                    ImGui::TreePop();
                }

                ImGui::PopID();
            }

            if (removeIndex >= 0)
                material.Slots.erase(material.Slots.begin() + removeIndex);

            ImGui::Separator();
            if (ImGui::NostalgiaButton("Add Slot"))
            {
                Zeyrixon::MaterialSlot slot;
                slot.SubmeshIndex = material.Slots.size() < submeshNames.size()
                    ? static_cast<int>(material.Slots.size()) : -1;
                material.Slots.push_back(slot);
            }

            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Load from .mtl..."))
            {
                const char* filterPatterns[1] = { "*.mtl" };
                const char* chosen = tinyfd_openFileDialog("Choose a material file", nullptr, 1, filterPatterns, "MTL file", 0);
                if (chosen)
                    material.ApplyMTL(chosen, submeshNames);
            }

            // Importing the builtin materials based on the mesh
            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Import Builtin"))
            {
                if (entity.HasComponent<Zeyrixon::MeshComponent>())
                {
                    std::string meshPath = entity.GetComponent<Zeyrixon::MeshComponent>().MeshPath;
                    if (meshPath == "builtin:cube")
                        material.ApplyMTL(std::string(Z_ENGINE_BUILD_PATH) + "/Models/Cube/cube.mtl", submeshNames);
                    if (meshPath == "builtin:sphere")
                        material.ApplyMTL(std::string(Z_ENGINE_BUILD_PATH) + "/Models/Sphere/sphere.mtl", submeshNames);
                    if (meshPath == "builtin:cylinder")
                        material.ApplyMTL(std::string(Z_ENGINE_BUILD_PATH) + "/Models/Cylinder/Cylinder.mtl", submeshNames);
                    if (meshPath == "builtin:camera")
                        material.ApplyMTL(std::string(Z_ENGINE_BUILD_PATH) + "/Models/Camera/Camera.mtl", submeshNames);
                }
            }

            // glTF files carry their own materials: copy them into editable slots.
            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Import from model"))
            {
                if (entity.HasComponent<Zeyrixon::MeshComponent>())
                {
                    auto mesh = Zeyrixon::MeshLibrary::Get(entity.GetComponent<Zeyrixon::MeshComponent>().MeshPath);
                    if (mesh && !mesh->GetImportedMaterials().empty())
                        material.Slots = mesh->GetImportedMaterials();
                }
            }
        });
        SetInspector("AI Controller", [](Zeyrixon::Entity entity)
        {
            auto& aiController = entity.GetComponent<Zeyrixon::AIControllerComponent>();
            aiController.ControlledEntityID = entity.GetComponent<Zeyrixon::IDComponent>().ID;

            char pathBuffer[512]{};
            std::strncpy(pathBuffer, aiController.BehaviorTreePath.c_str(), sizeof(pathBuffer) - 1);
            if (ImGui::InputText("Behavior Tree File", pathBuffer, sizeof(pathBuffer)))
                aiController.BehaviorTreePath = pathBuffer;

            if (ImGui::NostalgiaButton("Browse Behavior Trees..."))
            {
                const char* patterns[] = { "*.zbeht" };
                const char* chosen = tinyfd_openFileDialog("Choose Behavior Tree", nullptr, 4, patterns, "BehaviorTree", 0);
                if (chosen)
                {
                    std::error_code ec;
                    const fs::path relative = fs::relative(chosen, Zeyrixon::ScriptEngine::GetAssetRoot(), ec);
                    aiController.BehaviorTreePath = !ec && !relative.empty() && *relative.begin() != ".."
                        ? relative.generic_string() : std::string(chosen);
                }
            }
        });
    }
}

namespace Editor
{
    EditorLayer::EditorLayer(const std::string& startupProjectPath)
        : Layer("EditorLayer"), m_StartupProjectPath(startupProjectPath)
    {
        Zeyrixon::FramebufferSpecification spec;
        spec.Width = 1280;
        spec.Height = 720;
        m_Framebuffer = std::make_shared<Zeyrixon::OpenGLFramebuffer>(spec);

        // Content Browser / Assets panel icons, compiled into the binary.
        namespace E = Zeyrixon::Embedded;
        m_FolderClosedIcon = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::FolderClosedPng, E::FolderClosedPngSize);
        m_FolderOpenIcon   = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::FolderOpenPng, E::FolderOpenPngSize);
        m_FileIcon         = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::FilePng, E::FilePngSize);

        // Light gizmos drawn over each Light entity in the viewport.
        m_DirectionalLightIcon = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::DirectionalLightPng, E::DirectionalLightPngSize);
        m_PointLightIcon       = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::PointLightPng, E::PointLightPngSize);
        m_SpotLightIcon        = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::SpotLightPng, E::SpotLightPngSize);
    }

    EditorLayer::~EditorLayer()
    {
    }

    void EditorLayer::DrawGizmo()
    {
        if (m_ShowGameView)
            return;

        const glm::mat4 view = m_EditorCamera.GetView();
        const glm::mat4 projection = m_EditorCamera.GetProjection();

        ImGuizmo::SetOrthographic(m_EditorCamera.IsOrthographic());
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(m_ViewportMin.x, m_ViewportMin.y, m_ViewportSize.x, m_ViewportSize.y);

        // While the collider's own resize handles are showing, the transform gizmo would fight them for the mouse.
        const bool editingCollider = EditingColliderSlot(m_SelectedEntity);

        if (!m_SelectedEntity || m_GizmoOperation == 0 || editingCollider
            || !m_SelectedEntity.HasComponent<Zeyrixon::TransformComponent>())
            return;

        auto& transform = m_SelectedEntity.GetComponent<Zeyrixon::TransformComponent>();

        /* The gizmo works in WORLD space. For a root entity that is just its own transform, built exactly as
           before. For a child the gizmo sits on its world matrix, and a drag is turned back into a local
           transform (local = inverse(parent world) * new world) before it is written. */
        const bool hasParent = m_SelectedEntity.GetComponent<Zeyrixon::IDComponent>().ParentID != 0;
        const glm::mat4 parentWorld = hasParent ? m_ActiveWorld->GetParentWorldMatrix(m_SelectedEntity.Handle()) : glm::mat4(1.0f);

        glm::vec3 rotationDegrees = glm::degrees(transform.Rotation);

        float matrix[16];
        if (hasParent)
        {
            const glm::mat4 world = m_ActiveWorld->GetWorldMatrix(m_SelectedEntity.Handle());
            std::memcpy(matrix, glm::value_ptr(world), sizeof(matrix));
        }
        else
        {
            ImGuizmo::RecomposeMatrixFromComponents(
                glm::value_ptr(transform.Position), glm::value_ptr(rotationDegrees),
                glm::value_ptr(transform.Scale), matrix
            );
        }

        ImGuizmo::Manipulate(
            glm::value_ptr(view), glm::value_ptr(projection),
            static_cast<ImGuizmo::OPERATION>(m_GizmoOperation), ImGuizmo::WORLD, matrix
        );

        const bool gizmoUsing = ImGuizmo::IsUsing();
        auto* transformInfo = Zeyrixon::ComponentRegistry::Get().Find("Transform");

        // Drag just started: the transform hasn't been written yet this frame, so this is the "before" state.
        if (gizmoUsing && !m_GizmoWasUsing)
        {
            m_GizmoEntityID = m_SelectedEntity.GetComponent<Zeyrixon::IDComponent>().ID;
            m_GizmoBefore = (m_IsPlaying || !transformInfo)
                ? std::string()
                : Editor::SnapshotComponent(*transformInfo, m_SelectedEntity);
        }

        // The original write-back, unchanged.
        if (gizmoUsing && hasParent)
        {
            glm::mat4 newWorld;
            std::memcpy(glm::value_ptr(newWorld), matrix, sizeof(matrix));
            if (std::abs(glm::determinant(parentWorld)) > 1e-12f)
                transform.SetFromMatrix(glm::inverse(parentWorld) * newWorld);
        }
        else if (gizmoUsing)
        {
            glm::vec3 position, rotation, scale;
            ImGuizmo::DecomposeMatrixToComponents(
                matrix, glm::value_ptr(position), glm::value_ptr(rotation), glm::value_ptr(scale)
            );

            transform.Position = position;
            transform.Rotation = glm::radians(rotation);
            transform.Scale = scale;
        }

        // Drag just ended: record one undo step.
        if (!gizmoUsing && m_GizmoWasUsing)
        {
            if (!m_GizmoBefore.empty() && m_ActiveWorld && transformInfo)
            {
                std::string after = Editor::SnapshotComponent(*transformInfo, m_SelectedEntity);
                if (after != m_GizmoBefore)
                    m_History.Record(std::make_unique<EditComponentCommand>(
                        *m_ActiveWorld, m_GizmoEntityID, "Transform", std::move(m_GizmoBefore), std::move(after)));
            }
            m_GizmoBefore.clear();
        }

        m_GizmoWasUsing = gizmoUsing;
    }

    void EditorLayer::DrawColliderGizmo()
    {
        m_HoveredColliderHandle = -1;

        const bool canEdit = !m_ShowGameView && m_ActiveWorld && EditingColliderSlot(m_SelectedEntity)
            && m_SelectedEntity.HasComponent<Zeyrixon::TransformComponent>();
        if (!canEdit)
        {
            m_ActiveColliderHandle = -1;
            return;
        }

        // The collider handles work in world space, so for a child use its world transform (a root's is its own).
        const Zeyrixon::TransformComponent transform = m_ActiveWorld->GetWorldTransform(m_SelectedEntity.Handle());

        // From here on `collider` is the ONE slot the handles resize (the rest of this function only ever
        // deals with a single shape).
        auto& collider = m_SelectedEntity.GetComponent<Zeyrixon::ColliderComponent>().Slots[g_EditColliderSlot];

        // The shape exactly as the physics engine sees it, and its local axes as they point in the world.
        const Zeyrixon::Physics::ColliderShapeWorld shape = Zeyrixon::Physics::ComputeWorldShape(collider, transform);
        const glm::mat3 axes = glm::mat3_cast(shape.Rotation);   // column i = local axis i in world space

        /* One handle on each side of each axis. A box and a sphere get all six; a capsule's X and Z handles
           set the radius and its Y handles set the height. `Distance` is how far the handle sits from the
           centre, in world units. */
        struct Handle { int Id; int Axis; float Sign; float Distance; };
        Handle handles[6];
        int handleCount = 0;
        auto addPair = [&](int axis, float distance)
        {
            handles[handleCount++] = { axis * 2,     axis,  1.0f, distance };
            handles[handleCount++] = { axis * 2 + 1, axis, -1.0f, distance };
        };

        switch (collider.Shape)
        {
            case Zeyrixon::ColliderShape::Box:
                addPair(0, shape.HalfExtents.x);
                addPair(1, shape.HalfExtents.y);
                addPair(2, shape.HalfExtents.z);
                break;
            case Zeyrixon::ColliderShape::Sphere:
                addPair(0, shape.Radius);
                addPair(1, shape.Radius);
                addPair(2, shape.Radius);
                break;
            case Zeyrixon::ColliderShape::Capsule:
                addPair(0, shape.Radius);
                addPair(1, shape.HalfHeight);
                addPair(2, shape.Radius);
                break;
        }

        const glm::mat4 viewProjection = m_EditorCamera.GetProjection() * m_EditorCamera.GetView();

        // World position -> pixel position on screen. False when the point is behind the camera.
        auto project = [&](const glm::vec3& world, ImVec2& screen) -> bool
        {
            const glm::vec4 clip = viewProjection * glm::vec4(world, 1.0f);
            if (clip.w <= 0.0001f)
                return false;

            const glm::vec3 ndc = glm::vec3(clip) / clip.w;
            screen = ImVec2(m_ViewportMin.x + (ndc.x * 0.5f + 0.5f) * m_ViewportSize.x,
                            m_ViewportMin.y + (1.0f - (ndc.y * 0.5f + 0.5f)) * m_ViewportSize.y);
            return true;
        };

        const ImVec2 mouse = ImGui::GetMousePos();
        glm::vec3 rayOrigin, rayDirection;
        m_EditorCamera.ScreenPointToRay(glm::vec2(mouse.x - m_ViewportMin.x, mouse.y - m_ViewportMin.y),
                                        glm::vec2(m_ViewportSize.x, m_ViewportSize.y), rayOrigin, rayDirection);

        /* Where along a handle's axis (measured from the collider's centre) is the mouse pointing?
           A mouse ray and an axis are two lines in 3D that almost never touch, so we take the point on the
           axis that is CLOSEST to the ray. With the axis written P + s*A and the ray O + t*D (A and D unit
           length), minimising the distance between them gives
               s = (b*f - c) / (1 - b*b)     where  b = A.D,  c = A.(P-O),  f = D.(P-O)
           When the ray is parallel to the axis (1 - b*b ~ 0) there is no single closest point, so we report
           failure and the handle simply doesn't move that frame. */
        auto distanceAlongAxis = [&](const glm::vec3& axis, float& out) -> bool
        {
            const glm::vec3 toCenter = shape.Center - rayOrigin;
            const float b = glm::dot(axis, rayDirection);
            const float c = glm::dot(axis, toCenter);
            const float f = glm::dot(rayDirection, toCenter);
            const float denominator = 1.0f - b * b;
            if (denominator < 1e-4f)
                return false;

            out = (b * f - c) / denominator;
            return true;
        };

        constexpr float pickRadius = 10.0f;   // pixels around a handle in which the mouse counts as on it
        const bool altHeld = Zeyrixon::Input::IsKeyPressed(Z_KEY_LEFT_ALT);   // Alt + drag orbits the camera

        if (m_ActiveColliderHandle < 0)
        {
            // Not dragging: find the handle nearest the mouse, if it is close enough.
            if (m_ViewportHovered && !altHeld)
            {
                float closest = pickRadius;
                for (int i = 0; i < handleCount; ++i)
                {
                    ImVec2 screen;
                    if (!project(shape.Center + axes[handles[i].Axis] * handles[i].Sign * handles[i].Distance, screen))
                        continue;

                    const float dx = mouse.x - screen.x;
                    const float dy = mouse.y - screen.y;
                    const float distance = std::sqrt(dx * dx + dy * dy);
                    if (distance < closest)
                    {
                        closest = distance;
                        m_HoveredColliderHandle = handles[i].Id;
                    }
                }
            }

            if (m_HoveredColliderHandle >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                m_ActiveColliderHandle = m_HoveredColliderHandle;

                // Remember where on the handle we grabbed it; otherwise it would snap its centre to the cursor.
                m_ColliderGrabOffset = 0.0f;
                for (int i = 0; i < handleCount; ++i)
                {
                    float grabbed;
                    if (handles[i].Id == m_ActiveColliderHandle
                        && distanceAlongAxis(axes[handles[i].Axis] * handles[i].Sign, grabbed))
                        m_ColliderGrabOffset = grabbed - handles[i].Distance;
                }
            }
        }
        else if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            // Dragging: turn "the mouse is this far along the axis" back into the collider's own units.
            for (int i = 0; i < handleCount; ++i)
            {
                const Handle& handle = handles[i];
                float along;
                if (handle.Id != m_ActiveColliderHandle
                    || !distanceAlongAxis(axes[handle.Axis] * handle.Sign, along))
                    continue;

                const float wanted = std::max(along - m_ColliderGrabOffset, 0.01f);   // world units from the centre

                // The same clamp ComputeWorldShape uses; dividing by it undoes the entity's Scale.
                const glm::vec3 scale = glm::max(glm::abs(transform.Scale), glm::vec3(0.001f));

                switch (collider.Shape)
                {
                    case Zeyrixon::ColliderShape::Box:
                        collider.HalfExtents[handle.Axis] = wanted / scale[handle.Axis];
                        break;

                    case Zeyrixon::ColliderShape::Sphere:
                        collider.Radius = wanted / std::max({ scale.x, scale.y, scale.z });
                        break;

                    case Zeyrixon::ColliderShape::Capsule:
                        if (handle.Axis == 1)
                            collider.Height = std::max(2.0f * wanted / scale.y, 2.0f * collider.Radius);
                        else
                        {
                            collider.Radius = wanted / std::max(scale.x, scale.z);
                            collider.Height = std::max(collider.Height, 2.0f * collider.Radius);   // keep the caps from overlapping
                        }
                        break;
                }
            }
        }
        else
        {
            m_ActiveColliderHandle = -1;   // mouse released
        }

        // Draw the handles last, so they show the size the drag just produced.
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        for (int i = 0; i < handleCount; ++i)
        {
            const Handle& handle = handles[i];

            // Recompute from the (possibly just changed) collider, not from the values gathered above.
            const Zeyrixon::Physics::ColliderShapeWorld current = Zeyrixon::Physics::ComputeWorldShape(collider, transform);
            float distance = 0.0f;
            switch (collider.Shape)
            {
                case Zeyrixon::ColliderShape::Box:     distance = current.HalfExtents[handle.Axis]; break;
                case Zeyrixon::ColliderShape::Sphere:  distance = current.Radius; break;
                case Zeyrixon::ColliderShape::Capsule: distance = handle.Axis == 1 ? current.HalfHeight : current.Radius; break;
            }

            ImVec2 screen;
            if (!project(current.Center + glm::mat3_cast(current.Rotation)[handle.Axis] * handle.Sign * distance, screen))
                continue;

            const bool hot = handle.Id == m_ActiveColliderHandle || handle.Id == m_HoveredColliderHandle;
            const float radius = hot ? 7.0f : 5.0f;
            drawList->AddCircleFilled(screen, radius, hot ? IM_COL32(255, 200, 60, 255) : IM_COL32(255, 255, 255, 235));
            drawList->AddCircle(screen, radius, IM_COL32(20, 20, 20, 255), 0, 1.5f);
        }

        if (m_ActiveColliderHandle >= 0)
        {
            // A readout next to the cursor while dragging, in the collider's own units.
            char text[96];
            switch (collider.Shape)
            {
                case Zeyrixon::ColliderShape::Box:
                    std::snprintf(text, sizeof(text), "Half extents %.2f  %.2f  %.2f",
                                  collider.HalfExtents.x, collider.HalfExtents.y, collider.HalfExtents.z);
                    break;
                case Zeyrixon::ColliderShape::Sphere:
                    std::snprintf(text, sizeof(text), "Radius %.2f", collider.Radius);
                    break;
                default:
                    std::snprintf(text, sizeof(text), "Radius %.2f  Height %.2f", collider.Radius, collider.Height);
                    break;
            }
            drawList->AddText(ImVec2(mouse.x + 14.0f, mouse.y + 10.0f), IM_COL32(255, 255, 255, 255), text);
        }
    }

    void EditorLayer::DrawLightGizmos()
    {
        m_HoveredLightGizmo = Zeyrixon::Entity{};

        // Lights don't affect sprites, so there is nothing to show in the 2D view or the game view.
        if (m_ShowGameView || m_EditorCamera.Is2D() || !m_ActiveWorld)
            return;

        const glm::mat4 viewProjection = m_EditorCamera.GetProjection() * m_EditorCamera.GetView();

        // World position -> pixel position on screen. False when the point is behind the camera.
        auto project = [&](const glm::vec3& world, ImVec2& screen) -> bool
        {
            const glm::vec4 clip = viewProjection * glm::vec4(world, 1.0f);
            if (clip.w <= 0.0001f)
                return false;

            const glm::vec3 ndc = glm::vec3(clip) / clip.w;
            if (ndc.z < -1.0f || ndc.z > 1.0f)
                return false;

            screen = ImVec2(m_ViewportMin.x + (ndc.x * 0.5f + 0.5f) * m_ViewportSize.x,
                            m_ViewportMin.y + (1.0f - (ndc.y * 0.5f + 0.5f)) * m_ViewportSize.y);
            return true;
        };

        // A line between two world points; skipped if either end can't be projected.
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        auto line = [&](const glm::vec3& a, const glm::vec3& b, ImU32 color, float thickness)
        {
            ImVec2 sa, sb;
            if (project(a, sa) && project(b, sb))
                drawList->AddLine(sa, sb, color, thickness);
        };

        // A circle lying in the plane spanned by `axisA` and `axisB`, drawn as a ring of short lines.
        auto circle = [&](const glm::vec3& center, const glm::vec3& axisA, const glm::vec3& axisB,
                          float radius, ImU32 color, float thickness)
        {
            constexpr int segments = 48;
            glm::vec3 previous = center + axisA * radius;
            for (int i = 1; i <= segments; ++i)
            {
                const float angle = glm::two_pi<float>() * static_cast<float>(i) / static_cast<float>(segments);
                const glm::vec3 point = center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius;
                line(previous, point, color, thickness);
                previous = point;
            }
        };

        /* Is something solid between the camera and this point? The scene's depth buffer still holds this
           frame's picture, so read the depth under the point's pixel and compare it to the point's own
           distance. Both are measured along the camera's view direction, so this works for perspective and
           orthographic views alike. One-pixel read per light per frame is cheap. */
        const glm::mat4 view = m_EditorCamera.GetView();
        const glm::mat4 inverseViewProjection = glm::inverse(viewProjection);
        auto isOccluded = [&](const glm::vec3& world, const ImVec2& screen) -> bool
        {
            const int pixelX = static_cast<int>(screen.x - m_ViewportMin.x);
            const int pixelY = static_cast<int>(m_ViewportSize.y - (screen.y - m_ViewportMin.y));   // GL's origin is bottom-left
            if (pixelX < 0 || pixelY < 0 || pixelX >= static_cast<int>(m_ViewportSize.x) || pixelY >= static_cast<int>(m_ViewportSize.y))
                return false;

            GLint previousReadFramebuffer = 0;
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, m_Framebuffer->GetRendererID());

            float storedDepth = 1.0f;   // 1 = nothing drawn there
            glReadPixels(pixelX, pixelY, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &storedDepth);

            glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previousReadFramebuffer));

            // Stored depth is 0..1; undo the projection to find where that surface is in the world.
            const glm::vec2 ndc((screen.x - m_ViewportMin.x) / m_ViewportSize.x * 2.0f - 1.0f,
                                1.0f - (screen.y - m_ViewportMin.y) / m_ViewportSize.y * 2.0f);
            glm::vec4 surface = inverseViewProjection * glm::vec4(ndc, storedDepth * 2.0f - 1.0f, 1.0f);
            surface /= surface.w;

            const float surfaceDistance = -(view * surface).z;
            const float lightDistance = -(view * glm::vec4(world, 1.0f)).z;

            // A little slack so a light sitting right on a surface doesn't count as hidden by it.
            return surfaceDistance < lightDistance - std::max(0.1f, lightDistance * 0.01f);
        };

        const ImVec2 mouse = ImGui::GetMousePos();
        const bool mouseInViewport = mouse.x >= m_ViewportMin.x && mouse.x <= m_ViewportMin.x + m_ViewportSize.x
                                  && mouse.y >= m_ViewportMin.y && mouse.y <= m_ViewportMin.y + m_ViewportSize.y;

        constexpr float iconSize = 32.0f;   // pixels; the same size at any distance, like most editors
        constexpr float half = iconSize * 0.5f;
        float closestMouseDistance = half;  // must be inside the icon to count as hovered

        auto lights = m_ActiveWorld->GetRegistry().view<Zeyrixon::TransformComponent, Zeyrixon::LightComponent>();
        for (auto [handle, transform, light] : lights.each())
        {
            const glm::mat4 lightWorld = m_ActiveWorld->GetWorldMatrix(handle);   // a parented light is drawn where it really is
            const glm::vec3 lightPosition = glm::vec3(lightWorld[3]);

            ImVec2 center;
            if (!project(lightPosition, center))
                continue;

            Zeyrixon::Entity entity(handle, m_ActiveWorld.get());
            const bool selected = (entity == m_SelectedEntity);

            const std::shared_ptr<Zeyrixon::OpenGLTexture2D>& icon =
                light.Type == Zeyrixon::LightType::Directional ? m_DirectionalLightIcon
              : light.Type == Zeyrixon::LightType::Spot        ? m_SpotLightIcon
                                                               : m_PointLightIcon;
            if (!icon || !icon->IsLoaded())
                continue;

            // Hover: the nearest icon centre to the mouse, inside the icon's radius.
            if (mouseInViewport)
            {
                const float dx = mouse.x - center.x;
                const float dy = mouse.y - center.y;
                const float distance = std::sqrt(dx * dx + dy * dy);
                if (distance < closestMouseDistance)
                {
                    closestMouseDistance = distance;
                    m_HoveredLightGizmo = entity;
                }
            }
            const bool hovered = (m_HoveredLightGizmo == entity);

            // A pale disc behind the drawing keeps the black line art readable over dark parts of the scene
            // (and gives the icon a clear click target).
            // Behind a wall or other solid? Dim it (rather than hide it) so you can still find and click it.
            const float visibility = isOccluded(lightPosition, center) ? 0.35f : 1.0f;

            const float radius = half + 3.0f;
            drawList->AddCircleFilled(center, radius, IM_COL32(235, 235, 235, static_cast<int>((hovered || selected ? 235 : 170) * visibility)), 32);
            if (selected)
                drawList->AddCircle(center, radius, IM_COL32(255, 175, 40, 255), 32, 2.5f);
            else if (hovered)
                drawList->AddCircle(center, radius, IM_COL32(90, 150, 255, 255), 32, 2.0f);

            // The icons were loaded flipped (see the content browser icons), hence the swapped V coordinates.
            drawList->AddImage((void*)(intptr_t)icon->GetRendererID(),
                               ImVec2(center.x - half, center.y - half), ImVec2(center.x + half, center.y + half),
                               ImVec2(0, 1), ImVec2(1, 0), IM_COL32(255, 255, 255, static_cast<int>(255 * visibility)));

            // ---- Extra outlines for the selected light only ----
            if (!selected)
                continue;

            const ImU32 outerColor = IM_COL32(255, 200, 70, 230);
            const ImU32 innerColor = IM_COL32(255, 200, 70, 110);
            const glm::vec3 position = lightPosition;
            const glm::vec3 direction = Zeyrixon::LightComponent::GetDirection(lightWorld);

            // Two axes at right angles to the light's direction, for drawing circles around it.
            const glm::vec3 helperUp = std::abs(direction.y) > 0.99f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);
            const glm::vec3 axisA = glm::normalize(glm::cross(direction, helperUp));
            const glm::vec3 axisB = glm::cross(axisA, direction);

            switch (light.Type)
            {
                case Zeyrixon::LightType::Directional:
                {
                    // Parallel rays: a bundle of equal arrows along the direction the light travels.
                    constexpr float length = 3.0f;
                    constexpr float spread = 0.6f;
                    const glm::vec3 offsets[5] = { glm::vec3(0.f), axisA * spread, -axisA * spread, axisB * spread, -axisB * spread };
                    for (const glm::vec3& offset : offsets)
                        line(position + offset, position + offset + direction * length, outerColor, 1.5f);

                    // Arrow head on the middle ray.
                    const glm::vec3 tip = position + direction * length;
                    line(tip, tip - direction * 0.4f + axisA * 0.2f, outerColor, 1.5f);
                    line(tip, tip - direction * 0.4f - axisA * 0.2f, outerColor, 1.5f);
                    line(tip, tip - direction * 0.4f + axisB * 0.2f, outerColor, 1.5f);
                    line(tip, tip - direction * 0.4f - axisB * 0.2f, outerColor, 1.5f);
                    break;
                }

                case Zeyrixon::LightType::Point:
                {
                    // Three rings make a sphere the size of the light's range.
                    const glm::vec3 x(1.f, 0.f, 0.f), y(0.f, 1.f, 0.f), z(0.f, 0.f, 1.f);
                    circle(position, x, y, light.Range, outerColor, 1.5f);
                    circle(position, y, z, light.Range, outerColor, 1.5f);
                    circle(position, x, z, light.Range, outerColor, 1.5f);
                    break;
                }

                case Zeyrixon::LightType::Spot:
                {
                    // Same clamping the renderer applies, so the outline is what you actually get.
                    const float outer = glm::clamp(light.OuterConeAngle, 1.0f, 89.0f);
                    const float inner = glm::clamp(light.InnerConeAngle, 0.0f, outer);
                    const float range = std::max(light.Range, 0.01f);

                    // The cone's base sits where the edge of the beam meets the range.
                    auto drawCone = [&](float angleDegrees, ImU32 color, bool drawEdges)
                    {
                        const float angle = glm::radians(angleDegrees);
                        const glm::vec3 baseCenter = position + direction * (range * std::cos(angle));
                        const float baseRadius = range * std::sin(angle);
                        circle(baseCenter, axisA, axisB, baseRadius, color, 1.5f);

                        if (drawEdges)
                        {
                            line(position, baseCenter + axisA * baseRadius, color, 1.5f);
                            line(position, baseCenter - axisA * baseRadius, color, 1.5f);
                            line(position, baseCenter + axisB * baseRadius, color, 1.5f);
                            line(position, baseCenter - axisB * baseRadius, color, 1.5f);
                        }
                    };

                    drawCone(outer, outerColor, true);
                    drawCone(inner, innerColor, false);
                    break;
                }
            }
        }
    }

    void EditorLayer::DeleteEntity(Zeyrixon::Entity entity)
    {
        if (!m_ActiveWorld || !entity)
            return;

        FlushPendingEdit();

        // Deleting an entity deletes everything under it, so a selected child has to be let go too.
        if (m_SelectedEntity == entity || m_ActiveWorld->IsDescendantOf(m_SelectedEntity, entity))
            m_SelectedEntity = {};

        if (m_IsPlaying)
            m_ActiveWorld->DestroyEntity(entity);   // not undoable, Stop reverts play changes
        else
            m_History.Do(std::make_unique<EntityExistsCommand>(*m_ActiveWorld, entity, false));
    }

    void EditorLayer::BuildDefaultLayout(ImGuiID dockspaceId)
    {
        ImGui::DockBuilderRemoveNode(dockspaceId);
        ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetMainViewport()->Size);

        ImGuiID dockMain = dockspaceId;

        ImGuiID dockLeft = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Left, 0.20f, nullptr, &dockMain);
        ImGuiID dockRight = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.20f, nullptr, &dockMain);
        
        ImGuiID dockRightBottom = ImGui::DockBuilderSplitNode(dockRight, ImGuiDir_Down, 0.35f, nullptr, &dockRight);
        ImGuiID dockBottom = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Down, 0.30f, nullptr, &dockMain);
        ImGuiID dockBottomLeft = ImGui::DockBuilderSplitNode(dockBottom, ImGuiDir_Left, 0.25f, nullptr, &dockBottom);

        ImGui::DockBuilderDockWindow("Viewport", dockMain);
        ImGui::DockBuilderDockWindow("World", dockRight);
        ImGui::DockBuilderDockWindow("Properties", dockLeft);
        ImGui::DockBuilderDockWindow("Content Browser", dockBottomLeft);
        ImGui::DockBuilderDockWindow("Logger", dockBottom);
        ImGui::DockBuilderDockWindow("Assets", dockBottom);

        ImGui::DockBuilderFinish(dockspaceId);
    }

    void EditorLayer::OnImGuiRender()
    {
        ImGuizmo::BeginFrame();

        if (m_ShowPersonalizationDialog)
        {
            auto* imgui = Zeyrixon::Application::Get().GetImGuiLayer();
            ImGui::SetNextWindowSize(ImVec2(520, 620), ImGuiCond_FirstUseEver);
            ImGui::Begin("Personalization", &m_ShowPersonalizationDialog);
            if (ImGui::BeginTabBar("PersonalizationTabs"))
            {
                if (ImGui::BeginTabItem("Themes"))
                {
                    ImGui::TextUnformatted("Choose a starting point");
                    if (ImGui::NostalgiaButton("Zeyrixon Dark")) imgui->SetDarkThemeColors(); ImGui::SameLine();
                    if (ImGui::NostalgiaButton("Zeyrixon Light")) imgui->SetLightThemeColors();
                    if (ImGui::NostalgiaButton("ImGui Dark")) imgui->SetImGuiDarkThemeColors(); ImGui::SameLine();
                    if (ImGui::NostalgiaButton("ImGui Light")) imgui->SetImGuiLightThemeColors(); ImGui::SameLine();
                    if (ImGui::NostalgiaButton("Classic")) imgui->SetClassicImGuiThemeColors();

                    ImGui::SeparatorText("Create a custom theme");
                    if (ImGui::RadioButton("Based on current theme", &m_CustomThemeBase, 0)) {}
                    ImGui::SameLine();
                    if (ImGui::RadioButton("Based on dark", &m_CustomThemeBase, 1)) imgui->SetDarkThemeColors();
                    ImGui::SameLine();
                    if (ImGui::RadioButton("Based on light", &m_CustomThemeBase, 2)) imgui->SetLightThemeColors();
                    auto& style = ImGui::GetStyle();
                    ImGui::TextUnformatted("Colors");
                    const ImGuiCol editableColors[] = { ImGuiCol_WindowBg, ImGuiCol_ChildBg, ImGuiCol_PopupBg,
                        ImGuiCol_Text, ImGuiCol_TextDisabled, ImGuiCol_Border, ImGuiCol_Button,
                        ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive, ImGuiCol_FrameBg,
                        ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_Header,
                        ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive, ImGuiCol_Tab,
                        ImGuiCol_TabHovered, ImGuiCol_TabSelected, ImGuiCol_CheckMark,
                        ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive };
                    for (ImGuiCol color : editableColors)
                    {
                        ImGui::PushID(static_cast<int>(color));
                        ImGui::ColorEdit4(ImGui::GetStyleColorName(color), &style.Colors[color].x,
                            ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview);
                        ImGui::PopID();
                    }
                    ImGui::SeparatorText("Shape and spacing");
                    ImGui::SliderFloat("Window rounding", &style.WindowRounding, 0.0f, 16.0f);
                    ImGui::SliderFloat("Frame rounding", &style.FrameRounding, 0.0f, 16.0f);
                    ImGui::SliderFloat("Tab rounding", &style.TabRounding, 0.0f, 16.0f);
                    ImGui::SliderFloat("Frame border", &style.FrameBorderSize, 0.0f, 2.0f);
                    ImGui::SliderFloat("Window padding", &style.WindowPadding.x, 0.0f, 24.0f, "%.0f px");
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(70);
                    ImGui::SliderFloat("##WindowPaddingY", &style.WindowPadding.y, 0.0f, 24.0f, "%.0f px");
                    ImGui::InputText("Theme name", m_CustomThemeName, sizeof(m_CustomThemeName));
                    const std::string themeName(m_CustomThemeName);
                    if (ImGui::NostalgiaButton("Save custom theme") && IsSafeThemeName(themeName))
                    {
                        std::error_code ec;
                        fs::create_directories(GetThemeDirectory(), ec);
                        std::ofstream file(GetThemeDirectory() / (themeName + ".ini"));
                        if (file)
                        {
                            file << "[Theme]\n" << "name=" << themeName << '\n';
                            for (int i = 0; i < ImGuiCol_COUNT; ++i)
                            {
                                const ImVec4& c = style.Colors[i];
                                file << "color." << i << '=' << c.x << ',' << c.y << ',' << c.z << ',' << c.w << '\n';
                            }
                            file << "window_rounding=" << style.WindowRounding << '\n'
                                 << "frame_rounding=" << style.FrameRounding << '\n'
                                 << "tab_rounding=" << style.TabRounding << '\n'
                                 << "frame_border=" << style.FrameBorderSize << '\n'
                                 << "window_padding=" << style.WindowPadding.x << ',' << style.WindowPadding.y << '\n';
                        }
                    }
                    ImGui::SameLine();
                    if (ImGui::NostalgiaButton("Load custom theme"))
                    {
                        std::ifstream file(GetThemeDirectory() / (themeName + ".ini"));
                        std::string line;
                        while (std::getline(file, line))
                        {
                            const auto equals = line.find('=');
                            if (equals == std::string::npos) continue;
                            const std::string key = line.substr(0, equals);
                            std::istringstream values(line.substr(equals + 1));
                            if (key.rfind("color.", 0) == 0)
                            {
                                int index = -1; try { index = std::stoi(key.substr(6)); } catch (...) { continue; }
                                ImVec4 color; char comma1, comma2, comma3;
                                if (index >= 0 && index < ImGuiCol_COUNT && values >> color.x >> comma1 >> color.y >> comma2 >> color.z >> comma3 >> color.w
                                    && comma1 == ',' && comma2 == ',' && comma3 == ',') style.Colors[index] = color;
                            }
                            else if (key == "window_rounding") values >> style.WindowRounding;
                            else if (key == "frame_rounding") values >> style.FrameRounding;
                            else if (key == "tab_rounding") values >> style.TabRounding;
                            else if (key == "frame_border") values >> style.FrameBorderSize;
                            else if (key == "window_padding") { char comma; values >> style.WindowPadding.x >> comma >> style.WindowPadding.y; }
                        }
                    }
                    ImGui::SameLine();
                    if (ImGui::NostalgiaButton("Delete custom theme") && IsSafeThemeName(themeName))
                    {
                        std::error_code ec;
                        fs::remove(GetThemeDirectory() / (themeName + ".ini"), ec);
                    }
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::End();
        }

        m_ViewportHovered = false;
        Zeyrixon::Application::Get().GetImGuiLayer()->BlockEvents(true);

        if (!m_ActiveProject)
        {
            DrawProjectLauncher();
            return;
        }

        // Ctrl+Z / Ctrl+Y undo the world, so they only apply while the Main tab is the one showing.
        static bool s_MainTabWasOpen = true;
        if (s_MainTabWasOpen)
            HandleUndoShortcuts();

        static bool dockspaceOpen = true;

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);

        ImGuiWindowFlags hostFlags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking
            | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
            | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("EditorDockspaceHost", &dockspaceOpen, hostFlags);
        ImGui::PopStyleVar(3);

        // Get the id here, before the tab bar pushes its own ID scope, so it stays the same as before
        // and an existing imgui.ini layout keeps working.
        ImGuiID dockspaceId = ImGui::GetID("EditorDockspace");

        DrawMenuBar();

        /* The tab bar has to live INSIDE the host window (between its Begin and End). Calling it after
           End() leaves ImGui with no current window, so it falls back to the implicit "Debug" window.
           A tab item can't hold other windows either, so the "Main" tab instead holds the dockspace
           that every panel docks into. */
        if (!ImGui::DockBuilderGetNode(dockspaceId))
            BuildDefaultLayout(dockspaceId);

        bool mainTabOpen = false;
        if (ImGui::BeginTabBar("EditorTabs", ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll))
        {
            if (ImGui::BeginTabItem("Main"))
            {
                mainTabOpen = true;
                ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f));
                ImGui::EndTabItem();
            }

            // One tab per open behavior tree, in the order they were opened, right after Main.
            for (auto& tab : m_BTEditors)
            {
                ImGuiTabItemFlags flags = ImGuiTabItemFlags_None;
                if (tab->Dirty())
                    flags |= ImGuiTabItemFlags_UnsavedDocument;
                if (tab->RequestFocus)
                {
                    flags |= ImGuiTabItemFlags_SetSelected;
                    tab->RequestFocus = false;
                }

                if (ImGui::BeginTabItem(tab->Label.c_str(), &tab->Open, flags))
                {
                    tab->Draw();
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }

        // While another tab is showing, keep the Main dockspace alive so the panels stay docked
        // where they were instead of being undocked.
        if (!mainTabOpen)
            ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);
        s_MainTabWasOpen = mainTabOpen;

        ImGui::End();

        // Closing a tab with unsaved changes is refused for now (it would silently lose them).
        // Swap this for a Save / Discard / Cancel popup when you want one.
        for (auto& tab : m_BTEditors)
        {
            if (!tab->Open && tab->Dirty())
            {
                tab->Open = true;
                tab->Status = "Unsaved changes - save with Ctrl+S before closing.";
            }
        }
        m_BTEditors.erase(std::remove_if(m_BTEditors.begin(), m_BTEditors.end(),
            [](const std::unique_ptr<BTEditorTab>& tab) { return !tab->Open; }), m_BTEditors.end());

        // Panels are their own windows, so they're submitted after the host closes. Skipping them while
        // another tab is active hides them along with the Main tab.
        if (mainTabOpen)
        {
            DrawViewportPanel();
            DrawWorldOutlinerPanel();
            DrawPropertiesPanel();
            DrawLoggerPanel();
            DrawContentBrowserPanel();
            DrawAssetsPanel();
        }

        if (m_PendingEdit && !ImGui::IsAnyItemActive())
            FlushPendingEdit();
    }

    void EditorLayer::DrawProjectLauncher()
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImVec2 windowSize(420.0f, 160.0f);
        ImGui::SetNextWindowPos(ImVec2(
            viewport->WorkPos.x + (viewport->WorkSize.x - windowSize.x) * 0.5f,
            viewport->WorkPos.y + (viewport->WorkSize.y - windowSize.y) * 0.5f));
        ImGui::SetNextWindowSize(windowSize);

        ImGui::Begin("Zeyrixon", nullptr,
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove);

        ImGui::TextDisabled("No project loaded.");
        ImGui::Spacing();

        if (ImGui::NostalgiaButton("New Project", ImVec2(-1, 40)))
            NewProject();

        ImGui::Spacing();

        if (ImGui::NostalgiaButton("Open Project", ImVec2(-1, 40)))
            OpenProject();

        ImGui::End();
    }

    void EditorLayer::NewProject()
    {
        const char* parentDir = tinyfd_selectFolderDialog("Choose a location for the new project", nullptr);
        if (!parentDir)
            return;

        const char* name = tinyfd_inputBox("New Project", "Project name:", "MyGame");
        if (!name || name[0] == '\0')
            return;

        m_ActiveProject = Zeyrixon::Project::New(parentDir, name);
        if (m_ActiveProject)
        {
            Zeyrixon::Application::Get().ChangeWindowTitle(("Zeyrixon Editor - " + m_ActiveProject->GetName()).c_str());
            m_SelectedDirectory.clear();
            LoadStartupWorld();
        }
    }

    void EditorLayer::OpenProject()
    {
        // Probe which native dialog backend tinyfd will use, without showing a dialog.
        // "tinyfd_query" as the title makes tinyfd skip rendering anything and just
        // fill tinyfd_response with the backend name it selected (e.g. "zenity", "kdialog").
        tinyfd_messageBox("tinyfd_query", "", "info", "info", 1);
        Z_EDITOR_INFO("tinyfd selected backend: {0}", tinyfd_response);

        const char* filterPatterns[1] = { "*.zeyrixon" };
        const char* path = tinyfd_openFileDialog("Open Project", nullptr, 1, filterPatterns, "Zeyrixon Project", 0);

        if (!path)
            return;

        LoadProjectFromPath(path);
    }

    void EditorLayer::LoadProjectFromPath(const std::string& manifestPath)
    {
        m_ActiveProject = Zeyrixon::Project::Load(manifestPath);
        if (m_ActiveProject)
        {
            Zeyrixon::Application::Get().ChangeWindowTitle(("Zeyrixon Editor - " + m_ActiveProject->GetName()).c_str());
            m_SelectedDirectory.clear();
            LoadStartupWorld();
        }
        else
            Z_EDITOR_ERROR("Failed to open project from: {0}", manifestPath);
    }

    void EditorLayer::OnAttach()
    {
        RegisterComponentInspectors();

        if (!m_StartupProjectPath.empty())
            LoadProjectFromPath(m_StartupProjectPath);
    }

    void EditorLayer::OnDetach() {}

    void EditorLayer::OnUpdate(Zeyrixon::DeltaTime dt)
    {
        /* In Game View the editor camera can't start a new drag, but it still finished one
           that's in progress, so the cursor always gets released. */
        m_EditorCamera.OnUpdate(dt, m_ViewportHovered && !m_ShowGameView);

        if (m_IsPlaying && m_ActiveWorld)
        {
            m_ActiveWorld->OnUpdate(dt);

            // A script called World::ChangeWorld; swap now that the update (and its scripts) has returned.
            std::string nextWorldPath;
            if (Zeyrixon::ScriptEngine::ConsumeWorldChange(nextWorldPath))
            {
                std::shared_ptr<Zeyrixon::World> next = Zeyrixon::World::Load(nextWorldPath);
                if (next)
                {
                    m_ActiveWorld->OnRuntimeStop();

                    // Keep the first world of this Play session so Stop can bring it back.
                    if (!m_WorldBeforePlaySwitch)
                        m_WorldBeforePlaySwitch = m_ActiveWorld;

                    m_SelectedEntity = {};
                    m_ActiveWorld = next;
                    m_IsPlaying = m_ActiveWorld->OnRuntimeStart();
                }
                else
                    Z_EDITOR_ERROR("ChangeWorld: could not load '{0}', staying in the current world", nextWorldPath);
            }
        }

        m_Framebuffer->Bind();

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);

        if (m_ShowGameView)
        {
            // What the primary camera sees. Nothing is drawn if there isn't one.
            Zeyrixon::Entity camera = m_ActiveWorld ? m_ActiveWorld->GetPrimaryCamera() : Zeyrixon::Entity{};
            if (camera)
            {
                const auto& cameraData = camera.GetComponent<Zeyrixon::CameraComponent>();
                const glm::mat4 cameraView = m_ActiveWorld->GetWorldViewMatrix(camera.Handle());
                const glm::vec3 cameraPosition = m_ActiveWorld->GetWorldPosition(camera.Handle());

                const float aspect = m_ViewportSize.y > 0.f ? m_ViewportSize.x / m_ViewportSize.y : 1.f;

                Zeyrixon::WorldRenderer::RenderWorld(
                    *m_ActiveWorld, cameraView, cameraData.GetProjection(aspect), cameraPosition
                );

                Zeyrixon::WorldRenderer::RenderSprites(
                    *m_ActiveWorld, cameraView, cameraData.GetProjection(aspect)
                );
            }
        }
        else
        {
            const glm::mat4 view = m_EditorCamera.GetView();
            const glm::mat4 projection = m_EditorCamera.GetProjection();

            if (m_ActiveWorld)
            {
                Zeyrixon::WorldRenderer::RenderWorld(
                    *m_ActiveWorld, view, projection, m_EditorCamera.GetPosition()
                );
            }

            glDisable(GL_CULL_FACE);
            // The grid goes last: it's blended over the scene and needs the scene's depth.
            Zeyrixon::WorldRenderer::RenderGrid(view, projection, m_EditorCamera.GetPosition(), m_EditorCamera.Is2D());

            if (m_ActiveWorld)
                Zeyrixon::WorldRenderer::RenderSprites(*m_ActiveWorld, view, projection);

            // Physics wireframes, last so they sit on top. Colour tells the body type at a glance:
            // blue = static (no RigidBody, or Static), green = dynamic, yellow = kinematic. The selected
            // entity's collider is brighter.
            if (m_ShowColliders && m_ActiveWorld)
            {
                auto& registry = m_ActiveWorld->GetRegistry();
                for (auto [handle, localTransform, collider] : registry.view<Zeyrixon::TransformComponent, Zeyrixon::ColliderComponent>().each())
                {
                    const Zeyrixon::TransformComponent transform = m_ActiveWorld->GetWorldTransform(handle);   // parents included
                    glm::vec4 color(0.3f, 0.6f, 1.0f, 0.8f);
                    if (registry.all_of<Zeyrixon::RigidBodyComponent>(handle))
                    {
                        switch (registry.get<Zeyrixon::RigidBodyComponent>(handle).Type)
                        {
                            case Zeyrixon::BodyType::Dynamic:   color = glm::vec4(0.2f, 0.9f, 0.3f, 0.8f); break;
                            case Zeyrixon::BodyType::Kinematic: color = glm::vec4(1.0f, 0.85f, 0.2f, 0.8f); break;
                            default: break;
                        }
                    }

                    const bool selected = m_SelectedEntity && handle == m_SelectedEntity.Handle();

                    for (int i = 0; i < static_cast<int>(collider.Slots.size()); ++i)
                    {
                        glm::vec4 slotColor = color;
                        if (selected)
                        {
                            // The slot whose handles are showing is brighter still, so you can tell which is which.
                            const float brighten = (g_EditCollider && g_EditColliderSlot == i) ? 0.8f : 0.45f;
                            slotColor = glm::vec4(glm::mix(glm::vec3(color), glm::vec3(1.0f), brighten), 1.0f);
                        }

                        Zeyrixon::Physics::DrawColliderWireframe(collider.Slots[i], transform, slotColor);
                    }
                }

                Zeyrixon::DebugRenderer::Flush(view, projection);
            }
        }

        m_Framebuffer->Unbind();
    }

    void EditorLayer::OnEvent(Zeyrixon::Event& e)
    {
        Zeyrixon::EventDispatcher dispatcher(e);
        dispatcher.Dispatch<Zeyrixon::MouseScrolledEvent>([this](Zeyrixon::MouseScrolledEvent& event)
        {
            if (!m_ViewportHovered || m_ShowGameView)
                return false;

            m_EditorCamera.OnMouseScroll(event.GetYOffset());
            return true;
        });
    }

    void EditorLayer::DrawMenuBar()
    {
        if (!ImGui::BeginMenuBar())
            return;

        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::MenuItem("New Project")) NewProject();
            if (ImGui::MenuItem("Open Project")) OpenProject();
            if (ImGui::MenuItem("Save", nullptr, false, (bool)m_ActiveProject))
            {
                if (m_ActiveProject)
                    m_ActiveProject->Save();

                if (m_ActiveWorld && !m_ActiveWorld->Save())
                    Z_EDITOR_ERROR("Failed to save world '{0}'", m_ActiveWorld->GetWorldPath());
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit"))
        {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, !m_IsPlaying && m_History.CanUndo())) Undo();
            if (ImGui::MenuItem("Redo", "Ctrl+Y", false, !m_IsPlaying && m_History.CanRedo())) Redo();
            if (ImGui::MenuItem("Personalization", "", false, !m_ShowPersonalizationDialog)) m_ShowPersonalizationDialog = true;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) { ImGui::EndMenu(); }
        if (ImGui::BeginMenu("Window"))
        {
            if (ImGui::BeginMenu("Themes"))
            {
                if (ImGui::MenuItem("Dark Mode", "", false))
                    Zeyrixon::Application::Get().GetImGuiLayer()->SetDarkThemeColors();
                if (ImGui::MenuItem("ImGui Default Dark Mode", "", false))
                    Zeyrixon::Application::Get().GetImGuiLayer()->SetImGuiDarkThemeColors();

                if (ImGui::MenuItem("Light Mode", "", false))
                    Zeyrixon::Application::Get().GetImGuiLayer()->SetLightThemeColors();
                if (ImGui::MenuItem("ImGui Default Light Mode", "", false))
                    Zeyrixon::Application::Get().GetImGuiLayer()->SetImGuiLightThemeColors();

                if (ImGui::MenuItem("Dear Im Gui Classic Mode", "", false))
                    Zeyrixon::Application::Get().GetImGuiLayer()->SetClassicImGuiThemeColors();

                auto* imguiLayer = Zeyrixon::Application::Get().GetImGuiLayer();
                bool nostalgiaEnabled = imguiLayer->IsNostalgiaEnabled();
                if (ImGui::NostalgiaCheckbox("Nostalgia Mode", &nostalgiaEnabled))
                    imguiLayer->SetNostalgiaMode(nostalgiaEnabled);

                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) { ImGui::EndMenu(); }

        const float rightBlockWidth = 220.0f;
        ImGui::SameLine(ImGui::GetWindowWidth() - rightBlockWidth);

        if (ImGui::NostalgiaButton(m_IsPlaying ? "Stop" : "Play", ImVec2(60, 0)) && m_ActiveWorld)
        {
            if (m_IsPlaying)
            {
                m_ActiveWorld->OnRuntimeStop();
                m_IsPlaying = false;

                // Put back the world that was open before a script switched worlds.
                if (m_WorldBeforePlaySwitch)
                {
                    m_SelectedEntity = {};
                    m_ActiveWorld = std::move(m_WorldBeforePlaySwitch);
                    m_WorldBeforePlaySwitch.reset();
                }
            }
            else
            {
                // False means a script failed to compile; the errors are in the Logger panel.
                m_IsPlaying = m_ActiveWorld->OnRuntimeStart();
            }
        }

        ImGui::SameLine();
        if (ImGui::NostalgiaButton(m_ShowGameView ? "Game View" : "Editor View", ImVec2(140, 0)))
            m_ShowGameView = !m_ShowGameView;

        ImGui::EndMenuBar();
    }

    void EditorLayer::DrawViewportPanel()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("Viewport");

        ImVec2 viewportMin = ImGui::GetCursorScreenPos();
        m_ViewportMin = viewportMin;

        ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();
        if (m_ViewportSize.x != viewportPanelSize.x || m_ViewportSize.y != viewportPanelSize.y)
        {
            m_ViewportSize = viewportPanelSize;
            m_Framebuffer->Resize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
            m_EditorCamera.SetViewportSize(m_ViewportSize.x, m_ViewportSize.y);
        }

        uint32_t textureID = m_Framebuffer->GetColorAttachmentRenderID();
        ImGui::Image((void*)(intptr_t)textureID, m_ViewportSize, ImVec2(0, 1), ImVec2(1, 0));

        m_ViewportHovered = ImGui::IsWindowHovered() && !ImGuizmo::IsUsing();

        Zeyrixon::Application::Get().GetImGuiLayer()->BlockEvents(!m_ViewportHovered);

        // Light icons first, so the move/rotate gizmo of a selected light is drawn on top of its icon.
        DrawLightGizmos();
        DrawColliderGizmo();
        DrawGizmo();

        // No deleting while in Game View (the selection isn't visible there).
        if (!m_ShowGameView && DeleteKeyPressed() && m_SelectedEntity)
            DeleteEntity(m_SelectedEntity);

        // The toolbars only exist in Editor View.
        if (!m_ShowGameView)
        {
            ImVec2 padding = ImVec2(10.0f, 10.0f);
            ImGui::SetCursorScreenPos(ImVec2(viewportMin.x + padding.x, viewportMin.y + padding.y));

            ImGui::BeginGroup();

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.4f, 0.8f, 0.8f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                if (ImGui::NostalgiaButton("\uf245"))       { m_GizmoOperation = 0; }
                ImGui::SameLine();
                if (ImGui::NostalgiaButton("\U000F01BE"))   { m_GizmoOperation = ImGuizmo::TRANSLATE; }
                ImGui::SameLine();
                if (ImGui::NostalgiaButton("\U000F0D98"))   { m_GizmoOperation = ImGuizmo::ROTATE; }
                ImGui::SameLine();
                if (ImGui::NostalgiaButton("\U000F0A68"))   { m_GizmoOperation = ImGuizmo::SCALE; }
                ImGui::SameLine();
                ImGui::NostalgiaCheckbox("Colliders", &m_ShowColliders);

                ImGui::PopStyleVar();
                ImGui::PopStyleColor();

            ImGui::EndGroup();

            padding = ImVec2(10.0f, 10.0f);
            ImGui::SetCursorScreenPos(ImVec2(viewportPanelSize.x - padding.x, viewportMin.y + padding.y));

            float currentX = viewportMin.x + viewportPanelSize.x - padding.x;
            float targetY = viewportMin.y + padding.y;

            float itemSpacingX = 10.f;

            ImGui::BeginGroup();

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.4f, 0.8f, 0.8f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                float btnWidth1 = 60.0f;
                currentX -= btnWidth1;
                ImGui::SetCursorScreenPos(ImVec2(currentX, targetY));
                if (ImGui::NostalgiaButton("2D View", ImVec2(btnWidth1, 0)))
                    m_EditorCamera.SetViewType(Editor::EditorCamera::ViewType::View2D);

                float btnWidth2 = 60.0f;
                currentX -= (btnWidth2 + itemSpacingX);
                ImGui::SetCursorScreenPos(ImVec2(currentX, targetY));
                if (ImGui::NostalgiaButton("3D View", ImVec2(btnWidth2, 0)))
                    m_EditorCamera.SetViewType(Editor::EditorCamera::ViewType::View3D);

                float btnWidth3 = 100.0f;
                currentX -= (btnWidth3 + itemSpacingX);
                ImGui::SetCursorScreenPos(ImVec2(currentX, targetY));

                // The text after ### is the widget ID, so it stays the same when the label changes.
                const char* viewModeName = m_EditorCamera.IsOrthographic() ? "Orthographic" : "Perspective";
                const std::string viewModeLabel = std::string(viewModeName) + "###ViewMode";

                if (ImGui::NostalgiaButton(viewModeLabel.c_str(), ImVec2(btnWidth3, 0)))
                    ImGui::OpenPopup("ViewModePopup");

                // Open the menu just below the button instead of at the mouse.
                ImGui::SetNextWindowPos(ImVec2(currentX, targetY + ImGui::GetFrameHeight()));
                if (ImGui::BeginPopup("ViewModePopup"))
                {
                    if (ImGui::MenuItem("Perspective", nullptr, !m_EditorCamera.IsOrthographic()))
                        m_EditorCamera.SetProjectionType(Editor::EditorCamera::ProjectionType::Perspective);

                    if (ImGui::MenuItem("Orthographic", nullptr, m_EditorCamera.IsOrthographic()))
                        m_EditorCamera.SetProjectionType(Editor::EditorCamera::ProjectionType::Orthographic);

                    ImGui::EndPopup();
                }

                ImGui::PopStyleVar();
                ImGui::PopStyleColor();

            ImGui::EndGroup();
        }
        else
        {
            // Game View overlay: the camera's name, or a hint if there isn't a primary camera.
            Zeyrixon::Entity camera = m_ActiveWorld ? m_ActiveWorld->GetPrimaryCamera() : Zeyrixon::Entity{};
            if (camera)
            {
                const std::string& name = camera.GetComponent<Zeyrixon::TagComponent>().Tag;
                ImGui::SetCursorScreenPos(ImVec2(viewportMin.x + 10.0f, viewportMin.y + 10.0f));
                ImGui::TextDisabled("Game View - %s", name.c_str());
            }
            else
            {
                const char* message = "No primary camera. Add a Camera component to an entity and tick Primary.";
                const ImVec2 textSize = ImGui::CalcTextSize(message);
                ImGui::SetCursorScreenPos(ImVec2(
                    viewportMin.x + (m_ViewportSize.x - textSize.x) * 0.5f,
                    viewportMin.y + m_ViewportSize.y * 0.5f));
                ImGui::TextDisabled("%s", message);
            }
        }

        /* Click to select. Skipped over toolbar buttons and gizmo, and while Alt is held
           (Alt + left drag orbits the camera). */
        if (m_ViewportHovered
            && !m_ShowGameView   // NEW
            && m_ActiveWorld
            && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
            && !ImGui::IsAnyItemHovered()
            && !ImGuizmo::IsOver()
            && m_HoveredColliderHandle < 0 && m_ActiveColliderHandle < 0   // clicking a resize handle is not a click on empty space
            && !Zeyrixon::Input::IsKeyPressed(Z_KEY_LEFT_ALT))
        {
            const ImVec2 mouse = ImGui::GetMousePos();
            const glm::vec2 point(mouse.x - m_ViewportMin.x, mouse.y - m_ViewportMin.y);

            glm::vec3 origin, direction;
            m_EditorCamera.ScreenPointToRay(point, glm::vec2(m_ViewportSize.x, m_ViewportSize.y), origin, direction);

            // A light icon under the mouse wins over whatever mesh is behind it. An empty click gives an
            // invalid entity, which also deselects.
            if (m_HoveredLightGizmo)
                m_SelectedEntity = m_HoveredLightGizmo;
            else
                m_SelectedEntity = Zeyrixon::Picking::PickEntity(*m_ActiveWorld, origin, direction);
        }

        ImGui::End();
        ImGui::PopStyleVar();
    }

    void EditorLayer::DrawWorldOutlinerPanel()
    {
        ImGui::Begin("World");

        if (!m_ActiveWorld)
        {
            ImGui::TextDisabled("No world loaded.");
            ImGui::End();
            return;
        }

        // Deleting while the view loop is running can invalidate it, so the
        // actual deletion happens after the loop, using this.
        Zeyrixon::Entity entityToDelete;

        // Changing the hierarchy while the tree is being drawn would pull entities out from under the loop,
        // so drags and "create child" are noted here and carried out after it.
        struct PendingReparent { bool Valid = false; uint64_t Child = 0; uint64_t Parent = 0; } pendingReparent;
        Zeyrixon::Entity createChildOf;

        auto acceptEntityDrop = [&](uint64_t newParentID)
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ZEYRIXON_ENTITY"))
                pendingReparent = { true, *static_cast<const uint64_t*>(payload->Data), newParentID };
        };

        const bool worldOpen = ImGui::TreeNodeEx(m_ActiveWorld->GetName().c_str(), ImGuiTreeNodeFlags_DefaultOpen);

        // Dropping an entity on the world's own row takes it out of its parent.
        if (ImGui::BeginDragDropTarget())
        {
            acceptEntityDrop(0);
            ImGui::EndDragDropTarget();
        }

        if (worldOpen)
        {
            // One row per entity, with its children nested underneath.
            std::function<void(Zeyrixon::Entity)> drawNode = [&](Zeyrixon::Entity entity)
            {
                const auto& idComponent = entity.GetComponent<Zeyrixon::IDComponent>();
                const std::string& tag = entity.GetComponent<Zeyrixon::TagComponent>().Tag;
                const uint64_t entityID = idComponent.ID;
                const bool hasChildren = !idComponent.ChildIDs.empty();

                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
                if (!hasChildren)
                    flags |= ImGuiTreeNodeFlags_Leaf;
                if (m_SelectedEntity == entity)
                    flags |= ImGuiTreeNodeFlags_Selected;

                ImGui::PushID(static_cast<int>(static_cast<uint32_t>(entity.Handle())));
                const bool open = ImGui::TreeNodeEx(tag.c_str(), flags);

                if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
                    m_SelectedEntity = entity;

                // Drag a row onto another row to make it that entity's child.
                if (ImGui::BeginDragDropSource())
                {
                    ImGui::SetDragDropPayload("ZEYRIXON_ENTITY", &entityID, sizeof(entityID));
                    ImGui::TextUnformatted(tag.c_str());
                    ImGui::EndDragDropSource();
                }
                if (ImGui::BeginDragDropTarget())
                {
                    acceptEntityDrop(entityID);
                    ImGui::EndDragDropTarget();
                }

                if (ImGui::BeginPopupContextItem())
                {
                    m_SelectedEntity = entity;
                    if (ImGui::MenuItem("Save As Prefab"))
                    {
                        const std::string& tag = entity.GetComponent<Zeyrixon::TagComponent>().Tag;
                        const fs::path prefabPath = fs::path(m_ActiveProject->GetAssetDirectory())
                            / "Prefabs" / (tag + ".zfab");
                        SavePrefab(*m_ActiveWorld, entity, prefabPath.string());
                    }
                    if (ImGui::MenuItem("Create Child Entity"))
                        createChildOf = entity;
                    if (idComponent.ParentID != 0 && ImGui::MenuItem("Unparent"))
                        pendingReparent = { true, entityID, 0 };
                    if (ImGui::MenuItem("Delete Entity"))
                        entityToDelete = entity;
                    ImGui::EndPopup();
                }

                if (open)
                {
                    // Copy first: drawing a child can't change this list, but a copy costs nothing and can't dangle.
                    const std::vector<uint64_t> childIDs = idComponent.ChildIDs;
                    for (uint64_t childID : childIDs)
                    {
                        Zeyrixon::Entity child = m_ActiveWorld->FindEntityByID(childID);
                        if (child)
                            drawNode(child);
                    }
                    ImGui::TreePop();
                }

                ImGui::PopID();
            };

            auto view = m_ActiveWorld->GetRegistry().view<Zeyrixon::TagComponent, Zeyrixon::IDComponent>();
            for (auto [handle, tag, idComponent] : view.each())
            {
                if (idComponent.ParentID == 0)   // children are drawn by their parent
                    drawNode(Zeyrixon::Entity{ handle, m_ActiveWorld.get() });
            }
            ImGui::TreePop();
        }

        if (DeleteKeyPressed() && m_SelectedEntity)
            entityToDelete = m_SelectedEntity;

        if (ImGui::BeginPopupContextWindow(nullptr, ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if (ImGui::MenuItem("Create Entity"))
            {
                m_SelectedEntity = m_ActiveWorld->CreateEntity("Entity");
                RecordCreated(m_SelectedEntity);
            }

            if (ImGui::MenuItem("Create Sprite"))
            {
                Zeyrixon::Entity sprite = m_ActiveWorld->CreateEntity("Sprite");
                sprite.AddComponent<Zeyrixon::SpriteComponent>();
                m_SelectedEntity = sprite;
                RecordCreated(sprite);
            }

            if (ImGui::BeginMenu("Create Light"))
            {
                // Each light type gets sensible starting values: a sun is ~3, a bulb ~10, a torch ~30
                // (point and spot lights fade with distance, so they need more to look comparable).
                if (ImGui::MenuItem("Directional Light"))
                {
                    Zeyrixon::Entity entity = m_ActiveWorld->CreateEntity("Directional Light");
                    auto& light = entity.AddComponent<Zeyrixon::LightComponent>();
                    light.Type = Zeyrixon::LightType::Directional;
                    light.Intensity = 3.0f;
                    // Pitched down 50 degrees and turned 30, so it shines down and forward.
                    entity.GetComponent<Zeyrixon::TransformComponent>().Rotation = glm::radians(glm::vec3(-50.0f, 30.0f, 0.0f));
                    m_SelectedEntity = entity;
                    RecordCreated(entity);
                }

                if (ImGui::MenuItem("Point Light"))
                {
                    Zeyrixon::Entity entity = m_ActiveWorld->CreateEntity("Point Light");
                    auto& light = entity.AddComponent<Zeyrixon::LightComponent>();
                    light.Type = Zeyrixon::LightType::Point;
                    light.Intensity = 10.0f;
                    entity.GetComponent<Zeyrixon::TransformComponent>().Position = glm::vec3(0.0f, 3.0f, 0.0f);
                    m_SelectedEntity = entity;
                    RecordCreated(entity);
                }

                if (ImGui::MenuItem("Spot Light"))
                {
                    Zeyrixon::Entity entity = m_ActiveWorld->CreateEntity("Spot Light");
                    auto& light = entity.AddComponent<Zeyrixon::LightComponent>();
                    light.Type = Zeyrixon::LightType::Spot;
                    light.Intensity = 30.0f;
                    auto& transform = entity.GetComponent<Zeyrixon::TransformComponent>();
                    transform.Position = glm::vec3(0.0f, 4.0f, 0.0f);
                    transform.Rotation = glm::radians(glm::vec3(-90.0f, 0.0f, 0.0f));   // straight down
                    m_SelectedEntity = entity;
                    RecordCreated(entity);
                }

                ImGui::EndMenu();
            }

            ImGui::EndPopup();
        }

        if (pendingReparent.Valid)
            ReparentEntity(m_ActiveWorld->FindEntityByID(pendingReparent.Child),
                           m_ActiveWorld->FindEntityByID(pendingReparent.Parent));   // parent 0 = no entity = make a root

        if (createChildOf)
        {
            Zeyrixon::Entity child = m_ActiveWorld->CreateEntity("Entity");
            m_ActiveWorld->SetParent(child, createChildOf, false);   // a fresh entity has an identity transform, so nothing to keep
            m_SelectedEntity = child;
            RecordCreated(child);
        }

        if (entityToDelete)
            DeleteEntity(entityToDelete);

        ImGui::End();
    }

    void EditorLayer::ReparentEntity(Zeyrixon::Entity child, Zeyrixon::Entity newParent)
    {
        if (!m_ActiveWorld || !child)
            return;

        // Nothing to do, or it would make a loop (an entity under itself or its own descendant).
        const uint64_t newParentID = newParent ? newParent.GetComponent<Zeyrixon::IDComponent>().ID : 0;
        if (child.GetComponent<Zeyrixon::IDComponent>().ParentID == newParentID)
            return;
        if (newParent && (newParent == child || m_ActiveWorld->IsDescendantOf(newParent, child)))
            return;

        FlushPendingEdit();

        if (m_IsPlaying)
            m_ActiveWorld->SetParent(child, newParent, true);   // not undoable, Stop reverts play changes
        else
            m_History.Do(std::make_unique<SetParentCommand>(*m_ActiveWorld, child, newParent));
    }

    void EditorLayer::DrawPropertiesPanel()
    {
        ImGui::Begin("Properties");

        if (!m_SelectedEntity)
        {
            // With nothing selected, show the settings of the world itself.
            if (m_ActiveWorld)
            {
                ImGui::SeparatorText("World");
                float ambient = m_ActiveWorld->GetAmbientIntensity();
                if (ImGui::SliderFloat("Ambient Light", &ambient, 0.0f, 1.0f))
                    m_ActiveWorld->SetAmbientIntensity(ambient);
                ImGui::TextDisabled("0 = only lights light the scene.");

                glm::vec3 gravity = m_ActiveWorld->GetGravity();
                if (ImGui::XYZDragFloat3("Gravity", &gravity.x, 0.05f))
                    m_ActiveWorld->SetGravity(gravity);
                ImGui::TextDisabled("Units per second squared. Read when Play starts.");
            }
            else
                ImGui::TextDisabled("Nothing selected.");

            ImGui::End();
            return;
        }

        auto& components = Zeyrixon::ComponentRegistry::Get().GetAll();

        for (auto& info : components)
        {
            if (!info.DrawInspector || !info.Has(m_SelectedEntity))
                continue;

            ImGui::PushID(info.Name.c_str());

            bool open = ImGui::NostalgiaCollapsingHeader(info.Name.c_str(), ImGuiTreeNodeFlags_DefaultOpen);

            bool removeRequested = false;
            if (!info.Core && ImGui::BeginPopupContextItem())
            {
                if (ImGui::MenuItem("Remove Component"))
                    removeRequested = true;
                ImGui::EndPopup();
            }

            if (open)
            {
                const bool track = !m_IsPlaying && info.Serialize;
                const std::string before = track ? SnapshotComponent(info, m_SelectedEntity) : std::string();

                info.DrawInspector(m_SelectedEntity);

                if (track)
                {
                    std::string after = SnapshotComponent(info, m_SelectedEntity);
                    if (after != before)
                    {
                        const uint64_t id = m_SelectedEntity.GetComponent<Zeyrixon::IDComponent>().ID;

                        // A different component or entity than the pending edit: close the old one first.
                        if (m_PendingEdit && (m_PendingEdit->EntityID != id || m_PendingEdit->Component != info.Name))
                            FlushPendingEdit();

                        if (!m_PendingEdit)
                            m_PendingEdit = PendingEdit{ id, info.Name, before, {} };
                        m_PendingEdit->After = std::move(after);
                    }
                }
            }

            if (removeRequested)
                info.Remove(m_SelectedEntity);

            ImGui::PopID();
        }

        ImGui::Separator();

        if (ImGui::NostalgiaButton("Add Component"))
            ImGui::OpenPopup("AddComponentPopup");

        if (ImGui::BeginPopup("AddComponentPopup"))
        {
            for (auto& info : components)
            {
                if (info.Core || info.Has(m_SelectedEntity))
                    continue;

                if (ImGui::MenuItem(info.Name.c_str()))
                    info.Add(m_SelectedEntity);
            }
            ImGui::EndPopup();
        }

        ImGui::End();
    }

    // Renders `directory`'s children as tree nodes (folders) and leaves (files).
    // Folders are only expanded, and their own children listed, when the user
    // opens them - so this stays cheap even for large trees (e.g. Engine).
    void EditorLayer::DrawDirectoryTree(const fs::path& directory)
    {
        std::error_code ec;
        if (!fs::exists(directory, ec) || !fs::is_directory(directory, ec))
        {
            ImGui::TextDisabled("(missing: %s)", directory.string().c_str());
            return;
        }

        std::vector<fs::directory_entry> dirs;
        std::vector<fs::directory_entry> files;
        ListDirectoryContents(directory, dirs, files);

        for (const auto& entry : dirs)
            DrawDirectoryNode(entry.path(), entry.path().filename().string());

        for (const auto& entry : files)
            DrawFileLeaf(entry.path());
    }

    // One folder row: arrow + icon (open/closed) + label. Clicking the row
    // (not just the arrow, thanks to SpanAvailWidth) selects it as the
    // directory the Assets panel shows. `defaultOpen` is only used for the
    // Content Browser's pseudo-roots (Assets/Your Scripts) so real subfolders
    // stay collapsed until asked for.
    void EditorLayer::DrawDirectoryNode(const fs::path& directory, const std::string& label, bool defaultOpen)
    {
        ImGui::PushID(directory.string().c_str());

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (defaultOpen)
            flags |= ImGuiTreeNodeFlags_DefaultOpen;
        if (m_SelectedDirectory == directory)
            flags |= ImGuiTreeNodeFlags_Selected;

        bool open = ImGui::TreeNodeEx("##dir", flags);
        if (ImGui::IsItemClicked())
            m_SelectedDirectory = directory;

        ImGui::SameLine();
        const auto& folderIcon = open ? m_FolderOpenIcon : m_FolderClosedIcon;
        if (folderIcon && folderIcon->IsLoaded())
            ImGui::Image((void*)(intptr_t)folderIcon->GetRendererID(), ImVec2(16.0f, 16.0f), ImVec2(0, 1), ImVec2(1, 0));
        ImGui::SameLine();
        ImGui::TextUnformatted(label.c_str());

        if (open)
        {
            DrawDirectoryTree(directory);
            ImGui::TreePop();
        }

        ImGui::PopID();
    }

    // One file row: icon + name, no expand arrow. Mirrors DrawDirectoryNode's
    // call order (hidden TreeNodeEx first, then icon/text via SameLine) so the
    // icon reserves the same arrow-slot spacing a folder row gets - otherwise
    // file icons sit noticeably further left than folder icons at the same depth.
    void EditorLayer::DrawFileLeaf(const fs::path& file)
    {
        ImGui::PushID(file.string().c_str());

        ImGui::TreeNodeEx("##file", ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth);

        ImGui::SameLine();
        if (m_FileIcon && m_FileIcon->IsLoaded())
            ImGui::Image((void*)(intptr_t)m_FileIcon->GetRendererID(), ImVec2(16.0f, 16.0f), ImVec2(0, 1), ImVec2(1, 0));
        ImGui::SameLine();
        ImGui::TextUnformatted(file.filename().string().c_str());

        ImGui::PopID();
    }

    void EditorLayer::DrawLoggerPanel()
    {
        ImGui::Begin("Logger");

        auto buffer = Zeyrixon::Log::GetBuffer();
        if (!buffer)
        {
            ImGui::TextDisabled("Logging isn't initialised.");
            ImGui::End();
            return;
        }

        // Only copy the entries again when something new was logged.
        const uint64_t version = buffer->GetVersion();
        if (version != m_LogVersion)
        {
            buffer->CopyEntries(m_LogEntries);
            m_LogVersion = version;
        }

        if (ImGui::NostalgiaButton("Clear"))
            buffer->Clear();

        ImGui::SameLine();
        ImGui::NostalgiaCheckbox("Auto-scroll", &m_LogAutoScroll);

        ImGui::SameLine();
        ImGui::SetNextItemWidth(100.0f);
        ImGui::NostalgiaCombo("##LogLevel", &m_LogMinLevelIndex, k_LogLevelNames, IM_ARRAYSIZE(k_LogLevelNames));

        ImGui::SameLine();
        m_LogFilter.Draw("Filter", 200.0f);

        ImGui::Separator();

        const spdlog::level::level_enum minLevel = k_LogLevelValues[m_LogMinLevelIndex];

        // Which entries pass the level and text filters.
        static std::vector<int> visible;
        visible.clear();
        for (int i = 0; i < static_cast<int>(m_LogEntries.size()); ++i)
        {
            const Zeyrixon::LogEntry& entry = m_LogEntries[i];

            if (entry.Level < minLevel)
                continue;

            if (m_LogFilter.IsActive()
                && !m_LogFilter.PassFilter(entry.Message.c_str())
                && !m_LogFilter.PassFilter(entry.Logger.c_str()))
                continue;

            visible.push_back(i);
        }

        // Scrolls horizontally instead of wrapping, which keeps every row the same height
        // so the clipper below can skip the rows that aren't on screen.
        ImGui::BeginChild("LogScroll", ImVec2(0.0f, 0.0f), 0, ImGuiWindowFlags_HorizontalScrollbar);

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(visible.size()));
        while (clipper.Step())
        {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
            {
                const Zeyrixon::LogEntry& entry = m_LogEntries[visible[row]];

                ImGui::PushStyleColor(ImGuiCol_Text, LogLevelColor(entry.Level));
                ImGui::Text("[%s] %s: %s", entry.Time.c_str(), entry.Logger.c_str(), entry.Message.c_str());
                ImGui::PopStyleColor();
            }
        }
        clipper.End();

        // Stay pinned to the newest message, but only if the view was already at the bottom,
        // so scrolling up to read something isn't yanked away.
        if (m_LogAutoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
            ImGui::SetScrollHereY(1.0f);

        ImGui::EndChild();

        ImGui::End();
    }

    void EditorLayer::DrawContentBrowserPanel()
    {
        ImGui::Begin("Content Browser");

        if (m_ActiveProject)
        {
            if (ImGui::TreeNodeEx("Content", ImGuiTreeNodeFlags_DefaultOpen))
            {
                DrawDirectoryNode(m_ActiveProject->GetAssetDirectory(), "Assets", true);
                DrawDirectoryNode(m_ActiveProject->GetCodeDirectory(), "Your Scripts", true);
                ImGui::TreePop();
            }
        }

        // Engine's own source tree, rooted at the "Zeyrixon" engine module
        // (not the whole solution, which would also pull in ZeyrixonEditor/vendor/.git).
        fs::path engineRoot = fs::path(Z_ROOT_PATH) / "Zeyrixon";
        std::error_code engineEc;
        if (fs::is_directory(engineRoot, engineEc) && ImGui::TreeNodeEx("Engine", ImGuiTreeNodeFlags_DefaultOpen))
        {
            DrawDirectoryTree(engineRoot);
            ImGui::TreePop();
        }

        ImGui::End();
    }

    void EditorLayer::DrawAssetsPanel()
    {
        ImGui::Begin("Assets");

        if (!m_ActiveProject)
        {
            ImGui::TextDisabled("No project loaded.");
            ImGui::End();
            return;
        }

        // Nothing picked in the Content Browser yet (or a project was just
        // loaded) - default to the project's Assets folder.
        if (m_SelectedDirectory.empty())
            m_SelectedDirectory = m_ActiveProject->GetAssetDirectory();

        ImGui::TextDisabled("%s", m_SelectedDirectory.string().c_str());
        ImGui::Separator();

        std::error_code ec;
        if (!fs::exists(m_SelectedDirectory, ec) || !fs::is_directory(m_SelectedDirectory, ec))
        {
            ImGui::TextDisabled("(folder no longer exists)");
            ImGui::End();
            return;
        }

        std::vector<fs::directory_entry> dirs;
        std::vector<fs::directory_entry> files;
        ListDirectoryContents(m_SelectedDirectory, dirs, files);

        const float thumbnailSize = 64.0f;
        const float cellPadding = 16.0f;
        const float cellSize = thumbnailSize + cellPadding;

        float panelWidth = ImGui::GetContentRegionAvail().x;
        int columnCount = (int)(panelWidth / cellSize);
        if (columnCount < 1)
            columnCount = 1;

        ImGui::Columns(columnCount, nullptr, false);

        // Set by a cell when it is right-clicked; the single shared popup is opened after the grid is drawn.
        bool openItemPopup = false;

        // One grid cell: icon button on top, name wrapped/centered underneath.
        auto drawCell = [&](const fs::path& path, bool isDir)
        {
            ImGui::PushID(path.string().c_str());

            const auto& icon = isDir ? m_FolderClosedIcon : m_FileIcon;
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.08f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.15f));

            if (icon && icon->IsLoaded())
                ImGui::ImageButton("##thumb", (void*)(intptr_t)icon->GetRendererID(), ImVec2(thumbnailSize, thumbnailSize), ImVec2(0, 1), ImVec2(1, 0));
            else
                ImGui::NostalgiaButton("##thumb", ImVec2(thumbnailSize, thumbnailSize));

            ImGui::PopStyleColor(3);

            // Double-click a folder to navigate into it.
            if (isDir && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                m_SelectedDirectory = path;

            if (!isDir && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                m_ContextAsset = path;
                if (m_ContextAsset.extension() == ".zworld")
                    LoadWorld(m_ContextAsset.string());
                else if (m_ContextAsset.extension() == ".zbeht")
                    LoadBTEditor(m_ContextAsset.string());
            }

            // Right-click released over THIS cell: remember it and ask for the menu.
            if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
            {
                m_ContextAsset = path;
                openItemPopup = true;
            }

            std::string name = path.filename().string();
            float startX = ImGui::GetCursorPosX();
            ImVec2 textSize = ImGui::CalcTextSize(name.c_str());
            if (textSize.x < thumbnailSize)
                ImGui::SetCursorPosX(startX + (thumbnailSize - textSize.x) * 0.5f);

            ImGui::PushTextWrapPos(startX + thumbnailSize);
            ImGui::TextWrapped("%s", name.c_str());
            ImGui::PopTextWrapPos();

            ImGui::NextColumn();
            ImGui::PopID();
        };

        for (const auto& entry : dirs)
            drawCell(entry.path(), true);

        for (const auto& entry : files)
            drawCell(entry.path(), false);

        ImGui::Columns(1);

        // One popup for the whole panel, opened outside any PushID so OpenPopup/BeginPopup agree on the ID.
        if (openItemPopup)
            ImGui::OpenPopup("AssetItemPopup");

        if (ImGui::BeginPopup("AssetItemPopup"))
        {
            ImGui::TextDisabled("%s", m_ContextAsset.filename().string().c_str());
            ImGui::Separator();

            if (ImGui::MenuItem("Rename"))
            {
                Z_EDITOR_TRACE("Rename clicked for '{0}'", m_ContextAsset.string());
                const std::string currentName = m_ContextAsset.filename().string();
                strncpy(m_RenameBuffer, currentName.c_str(), sizeof(m_RenameBuffer) - 1);
                m_RenameBuffer[sizeof(m_RenameBuffer) - 1] = '\0';
                m_RenameError.clear();
                m_OpenRenamePopup = true;   // opened below, outside this popup
            }

            if (ImGui::MenuItem("Delete"))
            {
                std::error_code rmEc;
                if (fs::is_directory(m_ContextAsset, rmEc))
                    fs::remove_all(m_ContextAsset, rmEc);
                else
                    fs::remove(m_ContextAsset, rmEc);

                if (rmEc)
                    Z_EDITOR_WARN("Failed to remove '{0}': {1}", m_ContextAsset.string(), rmEc.message());
                else
                    Z_EDITOR_TRACE("Removed '{0}'", m_ContextAsset.string());

                m_ContextAsset.clear();
            }
            ImGui::EndPopup();
        }

        // Rename dialog. OpenPopup runs here, at panel level, so its ID matches BeginPopupModal below.
        if (m_OpenRenamePopup)
        {
            ImGui::OpenPopup("Rename Asset");
            m_OpenRenamePopup = false;
        }

        if (ImGui::BeginPopupModal("Rename Asset", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();

            bool confirm = ImGui::InputText("##rename", m_RenameBuffer, sizeof(m_RenameBuffer),
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

            if (!m_RenameError.empty())
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", m_RenameError.c_str());

            if (ImGui::NostalgiaButton("OK"))
                confirm = true;
            ImGui::SameLine();
            const bool cancel = ImGui::NostalgiaButton("Cancel");

            if (confirm)
            {
                const fs::path newName = m_RenameBuffer;
                const fs::path target = m_ContextAsset.parent_path() / newName;
                std::error_code renameEc;

                if (newName.empty() || newName.filename() != newName)
                    m_RenameError = "Enter a plain file or folder name.";
                else if (target == m_ContextAsset)
                    ImGui::CloseCurrentPopup();   // name unchanged
                else if (fs::exists(target, renameEc))
                    m_RenameError = "Something with that name already exists.";
                else
                {
                    fs::rename(m_ContextAsset, target, renameEc);
                    if (renameEc)
                        m_RenameError = renameEc.message();
                    else
                    {
                        Z_EDITOR_TRACE("Renamed '{0}' to '{1}'", m_ContextAsset.string(), target.string());
                        m_ContextAsset.clear();
                        ImGui::CloseCurrentPopup();
                    }
                }
            }

            if (cancel)
                ImGui::CloseCurrentPopup();

            ImGui::EndPopup();
        }

        if (ImGui::BeginPopupContextWindow(nullptr, ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if (ImGui::MenuItem("Create Folder"))
            {
                if (fs::create_directory(m_SelectedDirectory / "New Folder"))
                    Z_EDITOR_TRACE("Created a folder at: '{0}'", m_SelectedDirectory.string());
                else
                    Z_EDITOR_WARN("Failed to create a folder at: '{0}'", m_SelectedDirectory.string());
            }
            if (ImGui::MenuItem("Create World"))
            {
                std::filesystem::path filePath =
                    std::filesystem::path(m_SelectedDirectory) / "NewWorld.zworld";

                std::ofstream newWorld(filePath);

                if (!newWorld)
                    Z_EDITOR_WARN("Failed to create World!");

                newWorld << R"(<?xml version="1.0"?>)" << "\n";
                newWorld << R"(<World Name="NewWorld" Ambient="0" Gravity="0 -9.81000042 0">)" << "\n";
                newWorld << "</World>\n";
            }
            if (ImGui::MenuItem("Create Script"))
            {
                std::filesystem::path filePath =
                    std::filesystem::path(m_SelectedDirectory) / "NewScript.as";

                std::ofstream newScript(filePath);

                if (!newScript)
                    Z_EDITOR_WARN("Failed to create Script!");

                newScript << "class NewScript\n";
                newScript << R"({)" << "\n";
                newScript << R"(    void OnCreate())" << "\n";
                newScript << R"(    {)" << "\n";
                newScript << R"(        Log::Trace("Hello World!");)" << "\n";
                newScript << R"(    })" << "\n";
                newScript << R"(    void OnUpdate(float dt))" << "\n";
                newScript << R"(    {)" << "\n";
                newScript << R"(        Log::Trace("Script Updated");)" << "\n";
                newScript << R"(    })" << "\n";
                newScript << R"(    void OnDestroy())" << "\n";
                newScript << R"(    {)" << "\n";
                newScript << R"(        Log::Trace("Script destroyed!");)" << "\n";
                newScript << R"(    })" << "\n";
                newScript << R"(})" << "\n";
            }
            if (ImGui::MenuItem("Create Behavior Tree"))
            {
                std::filesystem::path filepath =
                    std::filesystem::path(m_SelectedDirectory) / "BehaviorTree.zbeht";

                std::ofstream newbt(filepath);

                if (!newbt)
                    Z_EDITOR_WARN("Failed to create Behavior Tree!");

                newbt << R"(<?xml version="1.0"?>)" << "\n";
                newbt << R"(<BehaviorTree Name="NewBT">)" << "\n";
                newbt << "</BehaviorTree>\n";

                LoadBTEditor(filepath.string());
            }

            ImGui::EndPopup();
        }

        ImGui::End();
    }

    void EditorLayer::LoadStartupWorld()
    {
        // Replacing the world while it is playing would leave scripts pointing at a dead world.
        if (m_IsPlaying && m_ActiveWorld)
            m_ActiveWorld->OnRuntimeStop();
        m_IsPlaying = false;
        m_WorldBeforePlaySwitch.reset();
        m_BTEditors.clear();   // tabs from the previous project point at files that are no longer the project's

        Zeyrixon::ScriptEngine::SetAssetRoot(m_ActiveProject->GetAssetDirectory());

        m_SelectedEntity = {};
        m_ActiveWorld = Zeyrixon::World::Load(m_ActiveProject->GetStartupWorldPath());

        if (!m_ActiveWorld)
            Z_EDITOR_ERROR("Failed to load startup world for project '{0}'", m_ActiveProject->GetName());
    }

    void EditorLayer::LoadWorld(std::string worldPath)
    {
        if (m_IsPlaying && m_ActiveWorld)
            m_ActiveWorld->OnRuntimeStop();
        m_IsPlaying = false;
        m_WorldBeforePlaySwitch.reset();

        Zeyrixon::ScriptEngine::SetAssetRoot(m_ActiveProject->GetAssetDirectory());

        m_SelectedEntity = {};
        m_ActiveWorld = Zeyrixon::World::Load(worldPath);

        if (!m_ActiveWorld)
            Z_EDITOR_ERROR("Failed to load world for project '{0}'", m_ActiveProject->GetName());
    }

    void EditorLayer::LoadBTEditor(std::string btPath)
    {
        const fs::path path = fs::path(btPath).lexically_normal();

        // Already open: just bring its tab to the front instead of opening a second copy.
        for (auto& tab : m_BTEditors)
        {
            if (tab->Path == path)
            {
                tab->RequestFocus = true;
                return;
            }
        }

        auto tab = std::make_unique<BTEditorTab>();
        if (!tab->Load(path))
        {
            Z_EDITOR_ERROR("Failed to open behavior tree '{0}'", btPath);
            return;
        }

        m_BTEditors.push_back(std::move(tab));   // AutoSelectNewTabs focuses it on the next frame
    }

    void EditorLayer::Undo()
    {
        // Play-mode changes are thrown away on Stop, so history is frozen while playing.
        if (m_IsPlaying) return;
        FlushPendingEdit();
        m_History.Undo();
    }

    void EditorLayer::Redo()
    {
        if (m_IsPlaying) return;
        FlushPendingEdit();
        m_History.Redo();
    }

    void EditorLayer::HandleUndoShortcuts()
    {
        ImGuiIO& io = ImGui::GetIO();

        // Don't steal Ctrl+Z from text fields, and don't undo in the middle of a drag.
        if (!io.KeyCtrl || io.WantTextInput || ImGui::IsAnyItemActive() + ImGuizmo::IsUsing())
            return;
        if (ImGui::IsKeyPressed(ImGuiKey_Z))
        {
            if (io.KeyShift)
                Redo();
            else
                Undo();
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_Y))
            Redo();
    }

    void EditorLayer::FlushPendingEdit()
    {
        if (!m_PendingEdit) return;

        if (m_ActiveWorld && m_PendingEdit->Before != m_PendingEdit->After)
            m_History.Record(std::make_unique<EditComponentCommand>(
            *m_ActiveWorld, m_PendingEdit->EntityID, m_PendingEdit->Component,
            std::move(m_PendingEdit->Before), std::move(m_PendingEdit->After))
        );

        m_PendingEdit.reset();
    }

    void EditorLayer::RecordCreated(Zeyrixon::Entity entity)
    {
        if (m_IsPlaying || !m_ActiveWorld || !entity) return;
        FlushPendingEdit();
        m_History.Record(std::make_unique<EntityExistsCommand>(*m_ActiveWorld, entity, true));
    }

    void EditorLayer::ResetHistory()
    {
        m_PendingEdit.reset();
        m_GizmoWasUsing = false;
        m_GizmoBefore.clear();
        m_History.Clear();
    }

    bool EditorLayer::SavePrefab(Zeyrixon::World& world, Zeyrixon::Entity root, const std::string& path)
    {
        pugi::xml_document doc;
        auto prefab = doc.append_child("Prefab");
        prefab.append_attribute("version") = 1;

        SaveEntityRecursive(world, root, prefab.append_child("Entity"));
        std::error_code ec;
        fs::create_directories(fs::path(path).parent_path(), ec);
        if (ec)
        {
            Z_EDITOR_ERROR("Could not create prefab directory: {0}", ec.message());
            return false;
        }

        if (!doc.save_file(path.c_str()))
        {
            Z_EDITOR_ERROR("Could not save prefab file: {0}", path);
            return false;
        }
        return true;
    }

    void EditorLayer::SaveEntityRecursive(Zeyrixon::World& world, Zeyrixon::Entity entity, pugi::xml_node node)
    {
        node.append_attribute("name") = entity.GetComponent<Zeyrixon::TagComponent>().Tag.c_str();

        for (auto& component : Zeyrixon::ComponentRegistry::Get().GetAll())
        {
            if (component.Serialize && component.Has(entity))
                component.Serialize(entity, node.append_child(component.Name));
        }

        for (Zeyrixon::Entity child : world.GetChildren(entity))
            SaveEntityRecursive(world, child, node.append_child("Entity"));
    }
}
