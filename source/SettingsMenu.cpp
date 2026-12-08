#include "SettingsMenu.h"
#include "Settings.h"
#include "SettingsSnapshot.h"
#include <SKSEMenuFramework.h>

void TriggerLayoutRefresh();
void RefreshPreviewLayout(const settings::Snapshot& a_previous);
bool PostSettingsTask(std::function<void()> a_task);

namespace settings_menu
{
    namespace
    {
        std::mutex mutex;
        settings::Snapshot draft;
        std::unordered_map<std::string, std::string> translations;
        bool dirty = false;
        enum class Action { Preview, Save, Reload };
        std::optional<Action> requested;
        bool registered = false;
        bool tooltipWrapAvailable = false;
        std::string status;

        const char* Translate(const char* a_key)
        {
            const auto it = translations.find(a_key);
            return it == translations.end() ? a_key : it->second.c_str();
        }

        std::string CanonicalLanguage(std::string_view a_name)
        {
            constexpr std::string_view whitespace = " \t\r\n";
            const auto first = a_name.find_first_not_of(whitespace);
            if (first == std::string_view::npos || a_name.size() > 64) { return "ENGLISH"; }
            std::string language(a_name.substr(first, a_name.find_last_not_of(whitespace) - first + 1));
            std::ranges::transform(language, language.begin(), [](unsigned char ch) {
                if (ch == '_') { return '-'; }
                return ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 'a' + 'A') : static_cast<char>(ch);
            });
            constexpr std::pair<std::string_view, std::string_view> supported[] {
                { "EN", "ENGLISH" }, { "DE", "GERMAN" }, { "FR", "FRENCH" }, { "IT", "ITALIAN" },
                { "ES", "SPANISH" }, { "PL", "POLISH" }, { "RU", "RUSSIAN" }, { "JA", "JAPANESE" },
                { "ZH", "CHINESE" }, { "CS", "CZECH" }
            };
            const auto base = std::string_view(language).substr(0, language.find('-'));
            for (const auto& [code, name] : supported) {
                if (base == code || language == name) { return std::string(name); }
            }
            if (language == "CHINESETRAD" || language == "CHINESETRADITIONAL") { return "CHINESE"; }
            return "ENGLISH";
        }

        bool LoadTranslation(const std::string& a_language)
        {
            std::ifstream file("Data/Interface/Translations/CompassNavigationOverhaul_" + a_language + ".txt", std::ios::binary);
            if (!file) { return false; }
            file.seekg(0, std::ios::end);
            const auto size = file.tellg();
            if (size < 2 || size > 256 * 1024) { return false; }
            file.seekg(0);
            std::string bytes(static_cast<std::size_t>(size), '\0');
            if (!file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) { return false; }
            if (bytes.size() < 2 || bytes.size() % 2 || static_cast<unsigned char>(bytes[0]) != 0xFF || static_cast<unsigned char>(bytes[1]) != 0xFE) {
                return false;
            }
            std::wstring wide((bytes.size() - 2) / 2, L'\0');
            std::memcpy(wide.data(), bytes.data() + 2, bytes.size() - 2);
            const int needed = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
            if (needed <= 0) { return false; }
            std::string utf8(needed, '\0');
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), utf8.data(), needed, nullptr, nullptr) != needed) { return false; }
            bool loaded = false;
            std::istringstream lines(utf8);
            for (std::string line; std::getline(lines, line);) {
                if (!line.empty() && line.back() == '\r') { line.pop_back(); }
                if (const auto tab = line.find('\t'); tab != std::string::npos && tab > 0 && tab + 1 < line.size()) {
                    translations.insert_or_assign(line.substr(0, tab), line.substr(tab + 1));
                    loaded = true;
                }
            }
            return loaded;
        }

        void Tooltip(const char* a_title)
        {
            if (!ImGuiMCP::IsItemHovered()) { return; }
            std::string key(a_title);
            if (key.ends_with("_Title")) { key.replace(key.size() - 6, 6, "_Desc"); }
            const char* description = Translate(key.c_str());
            if (description == key.c_str() || !ImGuiMCP::BeginTooltip()) { return; }
            if (tooltipWrapAvailable) {
                // The tooltip auto-sizes from its content. Wrapping at its current
                // window edge can trap it at the narrow width of the previous tooltip.
                const float wrapX = ImGuiMCP::GetCursorPosX() + ImGuiMCP::GetFontSize() * 28.0F;
                ImGuiMCP::PushTextWrapPos(wrapX);
            }
            ImGuiMCP::TextUnformatted(description);
            if (tooltipWrapAvailable) { ImGuiMCP::PopTextWrapPos(); }
            ImGuiMCP::EndTooltip();
        }

        bool IsBusy()
        {
            return requested && *requested != Action::Preview;
        }

        void ProcessRequest()
        {
            Action action;
            settings::Snapshot values;
            {
                std::lock_guard lock(mutex);
                if (!requested) { return; }
                action = *requested;
                values = draft;
                if (action == Action::Preview) { requested.reset(); }
            }

            if (action == Action::Preview) {
                const auto previous = settings::CaptureSnapshot();
                settings::SetPreview(values);
                RefreshPreviewLayout(previous);
                return;
            }

            const bool saved = action == Action::Save && settings::SaveSnapshot(values);
            if (saved || action == Action::Reload) {
                settings::ClearPreview();
                TriggerLayoutRefresh();
            } else {
                // A failed save can replace an outstanding preview request.
                const auto previous = settings::CaptureSnapshot();
                settings::SetPreview(values);
                RefreshPreviewLayout(previous);
            }

            const auto current = settings::CaptureSnapshot();
            std::lock_guard lock(mutex);
            if (saved || action == Action::Reload) {
                draft = current;
                dirty = false;
            }
            status = saved ? "$CNO_SMF_Saved" :
                action == Action::Reload ? "$CNO_SMF_Reloaded" : "$CNO_SMF_SaveFailed";
            requested.reset();
        }

        void QueueRequest(Action a_action)
        {
            if (IsBusy()) { return; }
            if (requested) {
                // Save or reload supersedes the queued preview. It uses the latest draft.
                requested = a_action;
            } else if (PostSettingsTask(ProcessRequest)) {
                requested = a_action;
            } else {
                status = "$CNO_SMF_TaskUnavailable";
            }
        }

        void Render(const char* a_section)
        {
            std::lock_guard lock(mutex);
            const bool busy = IsBusy();
            bool edited = false;
            ImGuiMCP::BeginDisabled(busy);
#define CNO_FLOAT(ns, name, section, key, title, minimum, maximum, fallback) \
            if (std::string_view(a_section) == section) { \
                static const std::string label = std::string(Translate(title)) + "###" section key; \
                auto& value = draft.ns##_##name; \
                if (ImGuiMCP::SliderFloat(label.c_str(), &value, minimum, maximum, "%.3f")) { \
                    value = std::isfinite(value) ? std::clamp(value, minimum, maximum) : fallback; \
                    edited = true; \
                } \
                Tooltip(title); \
            }
#define CNO_BOOL(ns, name, section, key, title, fallback) \
            if (std::string_view(a_section) == section) { \
                static const std::string label = std::string(Translate(title)) + "###" section key; \
                edited |= ImGuiMCP::Checkbox(label.c_str(), &draft.ns##_##name); \
                Tooltip(title); \
            }
#include "SettingsEntries.def"
#undef CNO_FLOAT
#undef CNO_BOOL
            if (std::string_view(a_section) == "Debug") {
                static const char* levels[]{
                    Translate("$CNO_SMF_Trace"), Translate("$CNO_SMF_Debug"), Translate("$CNO_SMF_Info"),
                    Translate("$CNO_SMF_Warning"), Translate("$CNO_SMF_Error"), Translate("$CNO_SMF_Critical"),
                    Translate("$CNO_SMF_Off")
                };
                edited |= ImGuiMCP::Combo(Translate("$CNO_SMF_LogLevel"), &draft.logLevel, levels, 7);
            }

            ImGuiMCP::Separator();
            const bool save = ImGuiMCP::Button(Translate("$CNO_SMF_Save")) && !busy;
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button(Translate("$CNO_SMF_Defaults")) && !busy) {
                draft = {};
                edited = true;
            }
            ImGuiMCP::SameLine();
            const bool reload = ImGuiMCP::Button(Translate("$CNO_SMF_Reload")) && !busy;
            ImGuiMCP::EndDisabled();

            if (edited) {
                dirty = true;
                status.clear();
            }
            if (reload) { QueueRequest(Action::Reload); }
            else if (save) { QueueRequest(Action::Save); }
            else if (edited) { QueueRequest(Action::Preview); }

            if (dirty) { ImGuiMCP::TextUnformatted(Translate("$CNO_SMF_Unsaved")); }
            if (!status.empty()) { ImGuiMCP::TextUnformatted(Translate(status.c_str())); }
        }

        void __stdcall RenderQuestList() { Render("QuestList"); }
        void __stdcall RenderCompass() { Render("Compass"); }
        void __stdcall RenderDisplay() { Render("Display"); }
        void __stdcall RenderDebug() { Render("Debug"); }
    }

    void SyncFromGame()
    {
        const auto current = settings::CaptureSnapshot();
        std::lock_guard lock(mutex);
        if (!dirty && !requested) { draft = current; }
    }

    void Register()
    {
        if (registered) { return; }
        const auto module = GetMenuFrameworkModule();
        constexpr const char* required[]{ "AddSectionItem", "igSliderFloat", "igCheckbox", "igButton", "igSameLine",
            "igSeparator", "igTextUnformatted", "igBeginTooltip", "igEndTooltip", "igIsItemHovered",
            "igBeginDisabled", "igEndDisabled", "igCombo_Str_arr" };
        if (!module || !std::ranges::all_of(required, [module](const char* name) { return GetProcAddress(module, name) != nullptr; })) {
            logger::warn("SKSE Menu Framework API unavailable/incomplete; Compass settings remain available through INI files");
            return;
        }
        constexpr const char* tooltipWrapExports[]{ "igPushTextWrapPos", "igPopTextWrapPos", "igGetFontSize", "igGetCursorPosX" };
        tooltipWrapAvailable = std::ranges::all_of(tooltipWrapExports, [module](const char* name) {
            return GetProcAddress(module, name) != nullptr;
        });
        const char* gameLanguage = nullptr;
        if (auto* collection = RE::INISettingCollection::GetSingleton()) {
            if (const auto* setting = collection->GetSetting("sLanguage:General");
                setting && setting->GetType() == RE::Setting::Type::kString) {
                gameLanguage = setting->GetString();
            }
        }
        auto language = CanonicalLanguage(gameLanguage ? gameLanguage : "");
        if (!LoadTranslation("ENGLISH")) {
            logger::warn("Compass English translation is missing or unreadable");
        }
        if (language != "ENGLISH" && !LoadTranslation(language)) {
            logger::warn("Compass translation for {} is unavailable; using English", language);
            language = "ENGLISH";
        }
        draft = settings::CaptureSnapshot();
        SKSEMenuFramework::SetSection("Compass Navigation Overhaul");
        SKSEMenuFramework::AddSectionItem(Translate("$CNO_Page_QuestList"), RenderQuestList);
        SKSEMenuFramework::AddSectionItem(Translate("$CNO_Page_Compass"), RenderCompass);
        SKSEMenuFramework::AddSectionItem(Translate("$CNO_SMF_PageMarkers"), RenderDisplay);
        SKSEMenuFramework::AddSectionItem(Translate("$CNO_SMF_PageDiagnostics"), RenderDebug);
        registered = true;
        logger::info("Registered SKSE Menu Framework settings, game language {}", language);
    }
}
