#include "Settings.h"
#include "SettingsSnapshot.h"
#include <clocale>

namespace
{
    void Require(bool value, const char* message)
    {
        if (!value) { throw std::runtime_error(message); }
    }
}

int main()
{
    try {
        const auto fixture = std::filesystem::current_path() /
            ("settings-fixture-" + std::to_string(GetCurrentProcessId()) + "-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        Require(std::filesystem::create_directory(fixture), "Fixture directory must be new");
        std::filesystem::current_path(fixture);
        std::filesystem::create_directories("Data/SKSE/Plugins");
        { std::ofstream f("Data/SKSE/Plugins/CompassNavigationOverhaul.ini"); f << "[Compass]\nfScale=135\n"; }
        { std::ofstream f("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini"); f << "[Compass]\nfScale=145\n"; }
        settings::Init("CompassNavigationOverhaul.ini");
        Require(settings::CaptureSnapshot().compass_scale == 145.0F, "User INI must override packaged defaults");
        settings::Snapshot expected;
#define CNO_FLOAT(ns, name, section, key, title, minimum, maximum, fallback) expected.ns##_##name = (minimum + maximum) * 0.5F;
#define CNO_BOOL(ns, name, section, key, title, fallback) expected.ns##_##name = !fallback;
#include "SettingsEntries.def"
#undef CNO_FLOAT
#undef CNO_BOOL
        expected.logLevel = 4;
        Require(settings::SaveSnapshot(expected), "Atomic settings save failed");
        settings::Reload();
        Require(settings::CaptureSnapshot() == expected, "All 26 settings must survive save/reload");
        auto invalid = expected;
        invalid.compass_scale = std::numeric_limits<float>::quiet_NaN();
        Require(!settings::SaveSnapshot(invalid), "Non-finite settings must not replace valid file");
        settings::Reload();
        Require(settings::CaptureSnapshot() == expected, "Rejected settings damaged previous values");
        expected.logLevel = 99;
        Require(settings::SaveSnapshot(expected), "Save with clamped log level failed");
        settings::Reload();
        Require(settings::CaptureSnapshot().logLevel == 6, "Log level clamp failed");
        Require(settings::SaveSnapshot({}), "Default settings save failed");
        settings::Reload();
        Require(settings::CaptureSnapshot() == settings::Snapshot{}, "Default settings restoration failed");
        std::filesystem::remove("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini");
        std::filesystem::create_directory("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini");
        Require(!settings::SaveSnapshot(expected), "Failed replacement must report failure");
        Require(std::filesystem::is_directory("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini"), "Failed save damaged destination");
        for (const auto& file : std::filesystem::directory_iterator("Data/SKSE/Plugins")) {
            Require(file.path().extension() != ".tmp", "Failed save leaked temporary file");
        }
        std::filesystem::remove("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini");
        expected.logLevel = 4;
        const std::string previousLocale = std::setlocale(LC_NUMERIC, nullptr);
        Require(std::setlocale(LC_NUMERIC, "German_Germany.1252") != nullptr, "German locale unavailable");
        Require(settings::SaveSnapshot(expected), "Locale roundtrip save failed");
        settings::Reload();
        const bool localeRoundtrip = settings::CaptureSnapshot() == expected;
        std::setlocale(LC_NUMERIC, previousLocale.c_str());
        std::filesystem::remove("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini");
        std::filesystem::remove("Data/SKSE/Plugins/CompassNavigationOverhaul.ini");
        settings::Reload();
        auto emptyDefaults = settings::Snapshot{};
        emptyDefaults.logLevel = static_cast<int>(logger::level::info);
        const bool removedOverrides = settings::CaptureSnapshot() == emptyDefaults;
        std::cout << "Locale-independent reload: " << (localeRoundtrip ? "PASS" : "FAIL") << '\n';
        std::cout << "Removed overrides restore defaults: " << (removedOverrides ? "PASS" : "FAIL") << '\n';
        Require(localeRoundtrip && removedOverrides, "Settings reload regression reproduced");
        for (const auto* value : { "nan", "inf", "1e100", "12.5junk", "12,5", "" }) {
            { std::ofstream f("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini"); f << "[Compass]\nfScale=" << value << '\n'; }
            settings::compass::scale = 133.0F;
            settings::Reload();
            Require(settings::CaptureSnapshot().compass_scale == 100.0F, "Malformed number escaped validation");
        }
        {
            std::ofstream f("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini", std::ios::binary);
            f << "[Compass]\nfScale=155.5\n" << std::string(1024 * 1024, ' ');
        }
        settings::Reload();
        Require(settings::CaptureSnapshot().compass_scale == 100.0F, "Oversized INI must not be partially applied");
        {
            std::ofstream f("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini", std::ios::binary);
            f << "\xEF\xBB\xBF[Compass]\nfScale=+1.555e2\n";
        }
        settings::Reload();
        Require(settings::CaptureSnapshot().compass_scale == 155.5F, "UTF-8 BOM/scientific/signed float input failed");
        { std::ofstream f("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini"); f << "[Compass]\nfOffsetX=30\n"; }
        settings::Reload();
        Require(settings::CaptureSnapshot().compass_scale == 100.0F, "Removed individual key retained stale value");
        const auto userFile = std::filesystem::path("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini");
        {
            std::ofstream file(userFile);
            file << " [ Compass\t ] ; compass layout\r\n"
                 << " fOffsetX = 30 # horizontal\r\n"
                 << " fScale=125 ; percent\r\n"
                 << "[Broken section\nfScale=170\n"
                 << "[Display]\nbUseMetricUnits=TrUe ; meters";
        }
        settings::Reload();
        const auto commented = settings::CaptureSnapshot();
        Require(commented.compass_scale == 125.0F && commented.compass_offsetX == 30.0F &&
            commented.display_useMetricUnits, "INI comments, whitespace or section isolation failed");
        std::filesystem::remove(userFile);
        settings::Reload();
        Require(settings::CaptureSnapshot() == emptyDefaults, "Deleted settings failed to restore defaults");
        {
            std::ofstream file("Data/SKSE/Plugins/CompassNavigationOverhaul.ini");
            file << "[Compass]\nfScale=143\n";
        }
        settings::Reload();
        Require(settings::CaptureSnapshot().compass_scale == 143.0F, "Base settings were not applied");
        Require(!std::filesystem::exists("Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini"),
            "Reload must not create a user override");
        std::cout << "Native settings tests: PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Settings test failed: " << error.what() << '\n';
        return 1;
    }
}
