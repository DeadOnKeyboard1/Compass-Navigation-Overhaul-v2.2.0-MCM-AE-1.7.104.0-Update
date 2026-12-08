#pragma once

namespace menu_test
{
    inline std::string clicked;
    inline bool disabled = false;
    inline bool edit = false;
    inline std::optional<float> sliderValue;
    inline int sliders = 0;
    inline int checkboxes = 0;
    inline bool hovered = false;
    inline bool tooltipOpen = false;
    inline float tooltipFontSize = 16.0F;
    inline float tooltipCursorX = 8.0F;
    inline std::optional<float> wrapX;
    inline std::optional<float> renderedWrapX;
    inline std::string tooltipText;
}

inline HMODULE GetMenuFrameworkModule() { return nullptr; }
namespace SKSEMenuFramework
{
    inline void SetSection(const char*) {}
    inline void AddSectionItem(const char*, void (__stdcall*)()) {}
}
namespace ImGuiMCP
{
    inline bool IsItemHovered() { return menu_test::hovered; }
    inline bool BeginTooltip() { return menu_test::tooltipOpen = true; }
    inline void EndTooltip() { menu_test::tooltipOpen = false; }
    inline float GetFontSize() { return menu_test::tooltipFontSize; }
    inline float GetCursorPosX() { return menu_test::tooltipCursorX; }
    inline void PushTextWrapPos(float value) { menu_test::wrapX = value; }
    inline void PopTextWrapPos() { menu_test::wrapX.reset(); }
    inline void BeginDisabled(bool value) { menu_test::disabled = value; }
    inline void EndDisabled() { menu_test::disabled = false; }
    inline bool SliderFloat(const char*, float* value, float minimum, float, const char*)
    {
        ++menu_test::sliders;
        if (!menu_test::edit || menu_test::disabled) { return false; }
        *value = menu_test::sliderValue.value_or(minimum);
        return true;
    }
    inline bool Checkbox(const char*, bool* value)
    {
        ++menu_test::checkboxes;
        if (!menu_test::edit || menu_test::disabled) { return false; }
        *value = !*value;
        return true;
    }
    inline bool Combo(const char*, int*, const char* const*, int) { return false; }
    inline void Separator() {}
    // Deliberately report clicks even when disabled: the caller must guard pending actions.
    inline bool Button(const char* title) { return menu_test::clicked == title; }
    inline void SameLine() {}
    inline void TextUnformatted(const char* text)
    {
        if (menu_test::tooltipOpen) {
            menu_test::tooltipText = text;
            menu_test::renderedWrapX = menu_test::wrapX;
        }
    }
}
