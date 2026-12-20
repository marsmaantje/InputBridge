#include "EditableSlider.h"
#include "UI/IconsFontAwesome6.h"
#include "imgui.h"

namespace UI {

namespace {
    bool s_editButtonsEnabled = true;

    // Per-widget "currently showing the typed-entry box instead of the
    // slider" state, keyed by the slider's own ImGui id via GetStateStorage.
    // This piggybacks on ImGui's existing ID stack, so it composes
    // correctly with call sites that already PushID() to disambiguate
    // duplicate labels (e.g. the DualSense trigger param sliders).
    bool IsEditing(ImGuiID id) {
        return ImGui::GetStateStorage()->GetBool(id, false);
    }
    void SetEditing(ImGuiID id, bool editing) {
        ImGui::GetStateStorage()->SetBool(id, editing);
    }

    // Draws the pen button immediately after whatever was just drawn (same
    // line). Toggles edit mode on press. No-op when edit buttons are
    // disabled in Settings, so disabling the option removes the button
    // entirely rather than just hiding it behind another click.
    void DrawPenButton(ImGuiID id, bool currentlyEditing) {
        if (!s_editButtonsEnabled) return;

        ImGui::SameLine();
        ImGui::PushID(static_cast<int>(id));
        const char* icon = currentlyEditing ? ICON_FA_CHECK : ICON_FA_PEN;
        if (ImGui::SmallButton(icon)) {
            SetEditing(id, !currentlyEditing);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(currentlyEditing ? "Done editing" : "Type an exact value");
        ImGui::PopID();
    }

    // Width of the pen button, including the gap before it.
    float PenButtonReserve() {
        if (!s_editButtonsEnabled) return 0.f;
        const ImGuiStyle& st = ImGui::GetStyle();
        const float wPen   = ImGui::CalcTextSize(ICON_FA_PEN).x;
        const float wCheck = ImGui::CalcTextSize(ICON_FA_CHECK).x;
        return (wPen > wCheck ? wPen : wCheck) + st.FramePadding.x * 2.f + st.ItemSpacing.x;
    }

    // Slider/input width that leaves room for the pen button inside the space
    // that is left on the line. Callers often use SetNextItemWidth(-FLT_MIN)
    // (fill the table cell); the button is drawn after the slider with
    // SameLine, so without this it lands outside the cell and is clipped.
    // A fixed width that already leaves room is left alone.
    float WidthForPen() {
        const float w     = ImGui::CalcItemWidth();
        const float avail = ImGui::GetContentRegionAvail().x;
        const float pen   = PenButtonReserve();
        if (pen <= 0.f || w + pen <= avail) return w;
        const float shrunk = avail - pen;
        return shrunk > 24.f ? shrunk : 24.f;
    }
}

void SetSliderEditButtonsEnabled(bool enabled) {
    s_editButtonsEnabled = enabled;
    // Note: doesn't force any in-progress edit boxes back to slider mode -
    // they'll revert next time the user confirms (Enter) or clicks away,
    // same as if the setting had been left enabled. Not worth the extra
    // state tracking for what's a rare mid-edit toggle-off.
}

bool GetSliderEditButtonsEnabled() {
    return s_editButtonsEnabled;
}

bool SliderInt(const char* label, int* v, int v_min, int v_max, const char* format, const char* tooltip) {
    const ImGuiID id = ImGui::GetID(label);
    const bool editing = s_editButtonsEnabled && IsEditing(id);

    bool changed = false;
    const float itemW = WidthForPen();
    ImGui::SetNextItemWidth(itemW);
    if (editing) {
        changed = ImGui::InputInt(label, v, 1, 100, ImGuiInputTextFlags_EnterReturnsTrue);
        if (*v < v_min) *v = v_min;
        if (*v > v_max) *v = v_max;
        // Confirmed with Enter, or clicked/tabbed away - either way, drop
        // back to the slider. IsItemDeactivated() covers "clicked away
        // without changing anything"; the EnterReturnsTrue branch covers
        // "confirmed with a new value".
        if (changed || ImGui::IsItemDeactivated())
            SetEditing(id, false);
    } else {
        changed = ImGui::SliderInt(label, v, v_min, v_max, format);
    }

    // Checked immediately after the slider/input widget (before the pen
    // button below), so this refers to that widget and not the pen button.
    if (ImGui::IsItemHovered()) {
        if (tooltip) ImGui::SetTooltip("%s\n\nCtrl+Click to type a value.", tooltip);
        else         ImGui::SetTooltip("Ctrl+Click to type a value.");
    }

    DrawPenButton(id, editing);
    return changed;
}

bool SliderFloat(const char* label, float* v, float v_min, float v_max, const char* format, const char* tooltip,
                 float typed_min, float typed_max) {
    const ImGuiID id = ImGui::GetID(label);
    const bool editing = s_editButtonsEnabled && IsEditing(id);

    // Typed entry may go beyond the drag range (NaN = same as the slider).
    const float lo = (typed_min == typed_min) ? typed_min : v_min;
    const float hi = (typed_max == typed_max) ? typed_max : v_max;

    bool changed = false;
    ImGui::SetNextItemWidth(WidthForPen());
    if (editing) {
        changed = ImGui::InputFloat(label, v, 0.0f, 0.0f, format, ImGuiInputTextFlags_EnterReturnsTrue);
        if (*v < lo) *v = lo;
        if (*v > hi) *v = hi;
        if (changed || ImGui::IsItemDeactivated())
            SetEditing(id, false);
    } else {
        changed = ImGui::SliderFloat(label, v, v_min, v_max, format);
    }

    if (ImGui::IsItemHovered()) {
        if (tooltip) ImGui::SetTooltip("%s\n\nCtrl+Click to type a value.", tooltip);
        else         ImGui::SetTooltip("Ctrl+Click to type a value.");
    }

    DrawPenButton(id, editing);
    return changed;
}

} // namespace UI
