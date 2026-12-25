#include <ZeyrixonEditor/Core/EditorElements.h>

#include <imgui_internal.h>

namespace ImGui
{
    static ImVec4 ShiftRgb(ImVec4 color, float amount)
    {
        color.x = ImClamp(color.x + amount, 0.0f, 1.0f);
        color.y = ImClamp(color.y + amount, 0.0f, 1.0f);
        color.z = ImClamp(color.z + amount, 0.0f, 1.0f);
        return color;
    }

    static void DrawVerticalGradient(ImDrawList* drawList, const ImRect& rect, ImVec4 top, ImVec4 bottom, float rounding = 0.0f)
    {
        if (rect.GetWidth() <= 0.0f || rect.GetHeight() <= 0.0f)
            return;
        if (rounding <= 0.0f)
        {
            drawList->AddRectFilledMultiColor(rect.Min, rect.Max, GetColorU32(top), GetColorU32(top),
                GetColorU32(bottom), GetColorU32(bottom));
            return;
        }
        const int start = drawList->VtxBuffer.Size;
        drawList->AddRectFilled(rect.Min, rect.Max, GetColorU32(top), rounding);
        ShadeVertsLinearColorGradientKeepAlpha(drawList, start, drawList->VtxBuffer.Size,
            rect.Min, ImVec2(rect.Min.x, rect.Max.y), GetColorU32(top), GetColorU32(bottom));
    }

    static void DrawGlossFade(ImDrawList* drawList, const ImRect& rect, ImVec4 base, float alpha, float heightRatio, float rounding)
    {
        const float height = rect.GetHeight() * heightRatio;
        if (height <= 1.0f || rect.GetWidth() <= 2.0f)
            return;
        ImVec4 top = ShiftRgb(base, 0.16f);
        top.w *= alpha;
        ImVec4 fade = top;
        fade.w = 0.0f;
        const ImVec2 min(rect.Min.x + 1.0f, rect.Min.y + 1.0f);
        const ImVec2 max(rect.Max.x - 1.0f, rect.Min.y + height);
        drawList->AddRectFilledMultiColor(min, max, GetColorU32(top), GetColorU32(top),
            GetColorU32(fade), GetColorU32(fade));
        drawList->AddLine(ImVec2(min.x + rounding, min.y), ImVec2(max.x - rounding, min.y), GetColorU32(top));
    }

    static void ApplyDockTabGradients(ImGuiWindow* window)
    {
        if (!window->DockIsActive || !window->DockNode || !window->DockNode->TabBar || !window->DockNode->HostWindow)
            return;
        ImGuiDockNode* node = window->DockNode;
        ImDrawList* drawList = node->HostWindow->DrawList;
        const ImGuiStyle& style = GetStyle();
        for (ImGuiWindow* tabWindow : node->Windows)
        {
            const ImRect tabRect = tabWindow->DC.DockTabItemRect;
            if (tabRect.GetWidth() <= 1.0f || tabRect.GetHeight() <= 1.0f)
                continue;
            const bool selected = node->SelectedTabId == tabWindow->TabId;
            const bool hovered = (tabWindow->DC.DockTabItemStatusFlags & ImGuiItemStatusFlags_HoveredRect) != 0;
            const ImGuiWindowDockStyleCol colorIndex = hovered ? ImGuiWindowDockStyleCol_TabHovered
                : selected ? (node->IsFocused ? ImGuiWindowDockStyleCol_TabSelected : ImGuiWindowDockStyleCol_TabDimmedSelected)
                : (node->IsFocused ? ImGuiWindowDockStyleCol_TabFocused : ImGuiWindowDockStyleCol_TabDimmed);
            const ImU32 basePacked = tabWindow->DockStyle.Colors[colorIndex];
            int firstVertex = -1;
            int lastVertex = -1;
            const float fillBottom = tabRect.Max.y - style.TabBarBorderSize;
            for (int i = 0; i < drawList->VtxBuffer.Size; ++i)
            {
                const ImDrawVert& vertex = drawList->VtxBuffer[i];
                if (vertex.col == basePacked && vertex.pos.x >= tabRect.Min.x && vertex.pos.x <= tabRect.Max.x
                    && vertex.pos.y >= tabRect.Min.y && vertex.pos.y <= fillBottom)
                {
                    if (firstVertex < 0)
                        firstVertex = i;
                    lastVertex = i;
                }
            }
            if (firstVertex < 0)
                continue;
            const ImVec4 base = ColorConvertU32ToFloat4(basePacked);
            const ImU32 top = ColorConvertFloat4ToU32(ShiftRgb(base, 0.16f));
            const ImU32 bottom = ColorConvertFloat4ToU32(ShiftRgb(base, -0.12f));
            ShadeVertsLinearColorGradientKeepAlpha(drawList, firstVertex, lastVertex + 1,
                tabRect.Min, ImVec2(tabRect.Min.x, fillBottom), top, bottom);
        }
    }

    bool NostalgiaBeginPanel(const char* name, bool* open, ImGuiWindowFlags flags)
    {
        const bool visible = Begin(name, open, flags);
        auto* layer = Zeyrixon::Application::Get().GetImGuiLayer();
        ImGuiWindow* window = GetCurrentWindow();
        if (!layer || !layer->IsNostalgiaEnabled() || window->SkipItems)
            return visible;

        const ImGuiStyle& style = GetStyle();
        const ImVec2 pos = window->Pos;
        const ImVec2 size = window->Size;
        const ImVec4 body = style.Colors[ImGuiCol_WindowBg];
        const float titleHeight = (window->Flags & ImGuiWindowFlags_NoTitleBar) ? 0.0f : GetFrameHeight();
        const ImRect bodyRect(ImVec2(pos.x + 1.0f, pos.y + titleHeight), ImVec2(pos.x + size.x - 1.0f, pos.y + size.y - 1.0f));
        DrawVerticalGradient(window->DrawList, bodyRect, ShiftRgb(body, 0.035f), ShiftRgb(body, -0.035f));
        ApplyDockTabGradients(window);
        return visible;
    }

    bool NostalgiaInputText(const char* label, char* buffer, size_t bufferSize, ImGuiInputTextFlags flags)
    {
        auto* layer = Zeyrixon::Application::Get().GetImGuiLayer();
        if (!layer || !layer->IsNostalgiaEnabled())
            return InputText(label, buffer, bufferSize, flags);
        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;
        const ImVec2 pos = window->DC.CursorPos;
        const ImVec2 size(CalcItemWidth(), GetFrameHeight());
        const ImRect frame(pos, ImVec2(pos.x + size.x, pos.y + size.y));
        const ImVec4 color = GetStyle().Colors[ImGuiCol_FrameBg];
        DrawVerticalGradient(window->DrawList, frame, ShiftRgb(color, 0.10f), ShiftRgb(color, -0.10f), GetStyle().FrameRounding);
        DrawGlossFade(window->DrawList, frame, color, 0.26f, 0.58f, GetStyle().FrameRounding);
        window->DrawList->AddRect(frame.Min, frame.Max, GetColorU32(GetStyle().Colors[ImGuiCol_Border]), GetStyle().FrameRounding);
        PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
        PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
        PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
        const bool changed = InputText(label, buffer, bufferSize, flags);
        PopStyleColor(3);
        return changed;
    }

    bool NostalgiaBeginTabItem(const char* label, bool* open, ImGuiTabItemFlags flags)
    {
        auto* layer = Zeyrixon::Application::Get().GetImGuiLayer();
        if (!layer || !layer->IsNostalgiaEnabled())
            return BeginTabItem(label, open, flags);
        if (GetCurrentWindow()->SkipItems)
            return BeginTabItem(label, open, flags);

        ImDrawList* drawList = GetWindowDrawList();
        drawList->ChannelsSplit(2);
        drawList->ChannelsSetCurrent(1);
        PushStyleColor(ImGuiCol_Tab, ImVec4(0, 0, 0, 0));
        PushStyleColor(ImGuiCol_TabHovered, ImVec4(0, 0, 0, 0));
        PushStyleColor(ImGuiCol_TabSelected, ImVec4(0, 0, 0, 0));
        PushStyleColor(ImGuiCol_TabDimmed, ImVec4(0, 0, 0, 0));
        PushStyleColor(ImGuiCol_TabDimmedSelected, ImVec4(0, 0, 0, 0));
        const bool selected = BeginTabItem(label, open, flags);
        PopStyleColor(5);

        const ImRect tab(GetItemRectMin(), GetItemRectMax());
        const bool hovered = IsItemHovered();
        const ImGuiStyle& style = GetStyle();
        const ImVec4 base = style.Colors[hovered ? ImGuiCol_TabHovered : selected ? ImGuiCol_TabSelected : ImGuiCol_Tab];
        drawList->ChannelsSetCurrent(0);
        DrawVerticalGradient(drawList, tab, ShiftRgb(base, 0.13f), ShiftRgb(base, -0.09f), style.TabRounding);
        DrawGlossFade(drawList, tab, base, 0.48f, 0.72f, style.TabRounding);
        drawList->AddRect(tab.Min, tab.Max, GetColorU32(style.Colors[ImGuiCol_Border]), style.TabRounding);
        drawList->ChannelsSetCurrent(1);
        if (!selected)
            drawList->ChannelsMerge();
        return selected;
    }

    void NostalgiaEndTabItem()
    {
        auto* layer = Zeyrixon::Application::Get().GetImGuiLayer();
        EndTabItem();
        if (layer && layer->IsNostalgiaEnabled())
            GetWindowDrawList()->ChannelsMerge();
    }

    bool NostalgiaButton(const char* label, const ImVec2& sizeArg, ImGuiButtonFlags flags)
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
        const ImU32 top = GetColorU32(adjustBrightness(baseColor, 0.10f));
        const ImU32 bottom = GetColorU32(adjustBrightness(baseColor, -0.10f));

        RenderNavCursor(bounds, id);
        const int vertexStart = window->DrawList->VtxBuffer.Size;
        window->DrawList->AddRectFilled(bounds.Min, bounds.Max, top, style.FrameRounding);
        ShadeVertsLinearColorGradientKeepAlpha(window->DrawList, vertexStart,
            window->DrawList->VtxBuffer.Size, bounds.Min, ImVec2(bounds.Min.x, bounds.Max.y), top, bottom);
        DrawGlossFade(window->DrawList, bounds, baseColor, 0.34f, 0.64f, style.FrameRounding);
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
        const ImU32 top = GetColorU32(adjustBrightness(baseColor, 0.10f));
        const ImU32 bottom = GetColorU32(adjustBrightness(baseColor, -0.10f));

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
            DrawGlossFade(window->DrawList, check_bb, baseColor, 0.30f, 0.62f, style.FrameRounding);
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

    bool NostalgicTreeNodeBehavior(ImGuiID id, ImGuiTreeNodeFlags flags, const char* label, const char* label_end)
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
        const ImU32 top = GetColorU32(adjust_brightness(base_color, 0.10f));
        const ImU32 bottom = GetColorU32(adjust_brightness(base_color, -0.10f));
        const int vertex_start = window->DrawList->VtxBuffer.Size;
        window->DrawList->AddRectFilled(frame_bb.Min, frame_bb.Max, top, style.FrameRounding);
        ShadeVertsLinearColorGradientKeepAlpha(window->DrawList, vertex_start,
            window->DrawList->VtxBuffer.Size, frame_bb.Min, ImVec2(frame_bb.Min.x, frame_bb.Max.y), top, bottom);
        DrawGlossFade(window->DrawList, frame_bb, base_color, 0.28f, 0.62f, style.FrameRounding);
        window->DrawList->AddRect(frame_bb.Min, frame_bb.Max, GetColorU32(style.Colors[ImGuiCol_Border]), style.FrameRounding);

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

    bool NostalgiaCollapsingHeader(const char* label, ImGuiTreeNodeFlags flags)
    {
        ImGuiWindow* window = GetCurrentWindow();
        if (window->SkipItems)
            return false;
        const ImGuiID id = window->GetID(label);
        return NostalgicTreeNodeBehavior(id, flags | ImGuiTreeNodeFlags_CollapsingHeader, label);
    }

    bool NostalgiaBeginCombo(const char* label, const char* preview_value, ImGuiComboFlags flags)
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
        base_color.x = ImClamp(base_color.x + 0.10f, 0.0f, 1.0f);
        base_color.y = ImClamp(base_color.y + 0.10f, 0.0f, 1.0f);
        base_color.z = ImClamp(base_color.z + 0.10f, 0.0f, 1.0f);
        const ImU32 top = GetColorU32(base_color);
        base_color = style.Colors[color_index];
        base_color.x = ImClamp(base_color.x - 0.10f, 0.0f, 1.0f);
        base_color.y = ImClamp(base_color.y - 0.10f, 0.0f, 1.0f);
        base_color.z = ImClamp(base_color.z - 0.10f, 0.0f, 1.0f);
        const ImU32 bottom = GetColorU32(base_color);
        const int vertex_start = window->DrawList->VtxBuffer.Size;
        window->DrawList->AddRectFilled(frame_bb.Min, frame_bb.Max, top, style.FrameRounding);
        ShadeVertsLinearColorGradientKeepAlpha(window->DrawList, vertex_start,
            window->DrawList->VtxBuffer.Size, frame_bb.Min, ImVec2(frame_bb.Min.x, frame_bb.Max.y), top, bottom);
        DrawGlossFade(window->DrawList, frame_bb, style.Colors[color_index], 0.28f, 0.62f, style.FrameRounding);
        window->DrawList->AddRect(frame_bb.Min, frame_bb.Max, GetColorU32(style.Colors[ImGuiCol_Border]), style.FrameRounding);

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

    bool NostalgiaCombo(const char* label, int* current_item, const char* const items[], int items_count, int height_in_items)
    {
        return NostalgiaComboDef(label, current_item, NostalgiaComboItemsGetter,
            (void*)items, items_count, height_in_items);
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
        auto* imguiLayer = Zeyrixon::Application::Get().GetImGuiLayer();
        if (imguiLayer && imguiLayer->IsNostalgiaEnabled())
        {
            const ImGuiCol frame_index = g.ActiveId == id ? ImGuiCol_FrameBgActive : hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg;
            const ImVec4 base = style.Colors[frame_index];
            DrawVerticalGradient(window->DrawList, frame_bb, ShiftRgb(base, 0.10f), ShiftRgb(base, -0.10f), style.FrameRounding);
            DrawGlossFade(window->DrawList, frame_bb, base, 0.30f, 0.66f, style.FrameRounding);
            window->DrawList->AddRect(frame_bb.Min, frame_bb.Max, GetColorU32(ImGuiCol_Border), style.FrameRounding);
        }
        else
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
            if (imguiLayer && imguiLayer->IsNostalgiaEnabled() && color_marker != 0)
            {
                const ImRect marker_bb(label_min, label_max);
                const ImVec4 marker_color = ColorConvertU32ToFloat4(color_marker);
                DrawVerticalGradient(window->DrawList, marker_bb, ShiftRgb(marker_color, 0.16f), ShiftRgb(marker_color, -0.16f), style.FrameRounding);
                DrawGlossFade(window->DrawList, marker_bb, marker_color, 0.52f, 0.74f, style.FrameRounding);
                window->DrawList->AddRect(marker_bb.Min, marker_bb.Max, GetColorU32(style.Colors[ImGuiCol_Border]), style.FrameRounding);
            }
            else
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

    bool XYZDragFloat3(const char* label, float v[3], float v_speed, float v_min, float v_max, const char* format, ImGuiSliderFlags flags)
    {
        return XYZDragScalarN(label, ImGuiDataType_Float, v, 3, v_speed, &v_min, &v_max, format, flags);
    }
}
