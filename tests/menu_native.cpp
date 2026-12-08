#include "../source/SettingsMenu.cpp"

namespace
{
    std::function<void()> queuedTask;
    bool taskAvailable = true;
    int previewRefreshes = 0;

    void Require(bool value, const char* message)
    {
        if (!value) { throw std::runtime_error(message); }
    }

    void CompleteTask()
    {
        Require(static_cast<bool>(queuedTask), "Expected a queued task");
        auto task = std::exchange(queuedTask, {});
        task();
    }
}

bool PostSettingsTask(std::function<void()> a_task)
{
    if (!taskAvailable) { return false; }
    Require(!queuedTask, "More than one settings task was queued");
    queuedTask = std::move(a_task);
    return true;
}

void TriggerLayoutRefresh()
{
    settings::Reload();
    settings_menu::SyncFromGame();
}

void RefreshPreviewLayout(const settings::Snapshot&)
{
    ++previewRefreshes;
}

int main()
{
    try {
        using namespace settings_menu;
        for (const auto& [input, expected] : std::initializer_list<std::pair<std::string_view, std::string_view>> {
            { "English", "ENGLISH" }, { " de-DE ", "GERMAN" }, { "french", "FRENCH" },
            { "it", "ITALIAN" }, { "es_ES", "SPANISH" }, { "pl-PL", "POLISH" },
            { "russian", "RUSSIAN" }, { "ja_JP", "JAPANESE" }, { "zh-tw", "CHINESE" },
            { "ChineseTraditional", "CHINESE" }, { "Czech", "CZECH" }, { "unknown", "ENGLISH" },
            { "", "ENGLISH" }
        }) {
            Require(CanonicalLanguage(input) == expected, "Language detection or fallback failed");
        }

        const auto initialDirectory = std::filesystem::current_path();
        const auto fixture = initialDirectory /
            ("menu-fixture-" + std::to_string(GetCurrentProcessId()) + "-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        Require(std::filesystem::create_directory(fixture), "Fixture directory must be new");
        std::filesystem::current_path(fixture);
        {
            const auto directory = std::filesystem::path("Data/Interface/Translations");
            std::filesystem::create_directories(directory);
            auto write = [&](const char* name, const wchar_t* text) {
                std::ofstream file(directory / name, std::ios::binary);
                const wchar_t bom = 0xFEFF;
                file.write(reinterpret_cast<const char*>(&bom), sizeof(bom));
                file.write(reinterpret_cast<const char*>(text), std::wcslen(text) * sizeof(wchar_t));
            };
            write("CompassNavigationOverhaul_ENGLISH.txt", L"$CNO_Example\tEnglish\r\n$CNO_Keep\tFallback\r\n");
            write("CompassNavigationOverhaul_JAPANESE.txt", L"$CNO_Example\t\u4F8B\r\n$CNO_Keep\t\r\n");
            Require(LoadTranslation("ENGLISH") && LoadTranslation("JAPANESE"), "UTF-16 locale load failed");
            Require(std::string_view(Translate("$CNO_Example")) == "\xE4\xBE\x8B", "Localized text was not decoded to UTF-8");
            Require(std::string_view(Translate("$CNO_Keep")) == "Fallback", "Empty locale entry overwrote English fallback");
            translations.emplace("$CNO_Example_Desc", "Scale at 100%.");
            Tooltip("$CNO_Example_Title");
            Require(menu_test::tooltipText.empty(), "Tooltip appeared without hovering");
            menu_test::hovered = true;
            tooltipWrapAvailable = true;
            Tooltip("$CNO_Example_Title");
            Require(menu_test::tooltipText == "Scale at 100%." && menu_test::renderedWrapX == 456.0F &&
                !menu_test::tooltipOpen && !menu_test::wrapX, "Tooltip text or wrap scope is incorrect");
            menu_test::tooltipFontSize = 24.0F;
            Tooltip("$CNO_Example_Title");
            Require(menu_test::renderedWrapX == 680.0F, "Tooltip width did not follow font size");
            tooltipWrapAvailable = false;
            Tooltip("$CNO_Example_Title");
            Require(menu_test::tooltipText == "Scale at 100%." && !menu_test::renderedWrapX,
                "Tooltip fallback failed without optional wrapping exports");
            menu_test::hovered = false;
            translations.clear();
        }

        settings::Init("CompassNavigationOverhaul.ini");
        SyncFromGame();
        taskAvailable = false;
        menu_test::clicked = "$CNO_SMF_Save";
        RenderCompass();
        Require(!requested && !status.empty(), "Unavailable task interface stranded save");
        taskAvailable = true;

        menu_test::clicked.clear();
        menu_test::edit = true;
        menu_test::sliders = menu_test::checkboxes = 0;
        const auto starting = settings::CaptureSnapshot();
        RenderCompass();
        Require(menu_test::sliders == 3 && menu_test::checkboxes == 0, "Compass page contains unrelated controls");
        Require(settings::CaptureSnapshot() == starting, "Render changed game settings off the game thread");
        Require(requested == Action::Preview && draft.compass_scale == 25.0F, "Slider did not queue preview");
        menu_test::edit = false;
        draft.compass_scale = 130.0F;
        QueueRequest(Action::Preview);
        CompleteTask();
        Require(settings::CaptureSnapshot().compass_scale == 130.0F && previewRefreshes == 1, "Preview did not coalesce to latest draft");
        const auto userFile = std::filesystem::path("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini");
        Require(!std::filesystem::exists(userFile), "Preview wrote settings to disk");
        TriggerLayoutRefresh();
        Require(settings::CaptureSnapshot().compass_scale == 130.0F && dirty, "HUD rebuild discarded preview");

        draft.compass_scale = 145.0F;
        QueueRequest(Action::Preview);
        menu_test::clicked = "$CNO_SMF_Save";
        RenderCompass();
        Require(requested == Action::Save, "Save did not supersede queued preview");
        menu_test::clicked = "$CNO_SMF_Defaults";
        RenderCompass();
        Require(draft.compass_scale == 145.0F, "Pending save did not guard draft");
        CompleteTask();
        Require(std::filesystem::is_regular_file(userFile) && !dirty && !requested, "Save did not commit and clear state");
        Require(settings::CaptureSnapshot().compass_scale == 145.0F, "Save lost latest draft");

        RenderCompass();
        CompleteTask();
        Require(settings::CaptureSnapshot().compass_scale == 100.0F && dirty, "Defaults were not previewed live");
        menu_test::clicked = "$CNO_SMF_Reload";
        RenderCompass();
        CompleteTask();
        Require(draft.compass_scale == 145.0F && !dirty, "Reload did not discard preview and restore saved settings");

        menu_test::clicked.clear();
        menu_test::edit = true;
        menu_test::sliderValue = 5000.0F;
        RenderCompass();
        Require(draft.compass_scale == 200.0F && draft.compass_offsetX == 1000.0F,
            "Typed slider values were not clamped before preview");
        CompleteTask();
        menu_test::sliderValue = (std::numeric_limits<float>::quiet_NaN)();
        RenderCompass();
        Require(draft.compass_scale == 100.0F && draft.compass_offsetX == 0.0F,
            "Non-finite typed slider values did not use defaults");
        CompleteTask();
        menu_test::sliderValue.reset();
        menu_test::edit = false;

        std::filesystem::remove(userFile);
        std::filesystem::create_directory(userFile);
        dirty = true;
        draft.compass_scale = 166.0F;
        QueueRequest(Action::Preview);
        QueueRequest(Action::Save);
        CompleteTask();
        Require(dirty && !requested && status == "$CNO_SMF_SaveFailed", "Failed save did not preserve draft");
        Require(settings::CaptureSnapshot().compass_scale == 166.0F, "Failed save dropped live preview");
        Require(!menu_test::disabled, "Unbalanced disabled scope");
        std::cout << "Native live menu, save/reload and translation tests: PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Menu test failed: " << error.what() << '\n';
        return 1;
    }
}
