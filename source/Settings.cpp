#include "Settings.h"
#include "SettingsSnapshot.h"

#include <filesystem>
#include "utils/Logger.h"

namespace settings
{

	static std::string s_iniFileName = "CompassNavigationOverhaul.ini";


	static constexpr auto userIni = "Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini";
	static bool s_previewActive = false;

	static std::string_view TrimIni(std::string_view a_text)
	{
		constexpr std::string_view whitespace = " \t\r";
		const auto first = a_text.find_first_not_of(whitespace);
		if (first == std::string_view::npos) {
			return {};
		}
		return a_text.substr(first, a_text.find_last_not_of(whitespace) - first + 1);
	}

	static void ParseIniDirect(const std::filesystem::path& a_path)
	{
		std::ifstream file(a_path, std::ios::binary | std::ios::ate);
		if (!file.is_open()) {
			return;
		}

		const auto size = file.tellg();
		if (size < 0 || size > 1024 * 1024) {
			logger::warn("Ignoring oversized or unreadable settings file");
			return;
		}
		std::string content(static_cast<std::size_t>(size), '\0');
		file.seekg(0);
		if (!file.read(content.data(), static_cast<std::streamsize>(content.size()))) { return; }

		std::string_view sv = content;
		if (sv.size() >= 3 &&
			static_cast<unsigned char>(sv[0]) == 0xEF &&
			static_cast<unsigned char>(sv[1]) == 0xBB &&
			static_cast<unsigned char>(sv[2]) == 0xBF) {
			sv.remove_prefix(3);
		}

		std::string currentSection;
		while (!sv.empty()) {
			const auto newline = sv.find('\n');
			auto line = sv.substr(0, newline);
			sv.remove_prefix(newline == std::string_view::npos ? sv.size() : newline + 1);
			line = TrimIni(line.substr(0, line.find_first_of(";#")));
			if (line.empty()) {
				continue;
			}

			if (line.front() == '[') {
				currentSection = line.back() == ']' ? TrimIni(line.substr(1, line.size() - 2)) : std::string_view{};
				for (auto& c : currentSection) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				continue;
			}

			const auto eqPos = line.find('=');
			if (eqPos == std::string_view::npos || currentSection.empty()) {
				continue;
			}

			const auto key = TrimIni(line.substr(0, eqPos));
			const std::string val(TrimIni(line.substr(eqPos + 1)));
			std::string lowerKey(key);
			for (auto& c : lowerKey) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

			auto parseBool = [](const std::string& v) -> std::optional<bool> {
				std::string lower = v;
				for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				if (lower == "1" || lower == "true") return true;
				if (lower == "0" || lower == "false") return false;
				return std::nullopt;
			};
			auto parseFloat = [](const std::string& v) -> std::optional<float> {
				std::istringstream number(v);
				number.imbue(std::locale::classic());
				float value = 0.0F;
				if (!(number >> std::noskipws >> value) || number.peek() != std::char_traits<char>::eof() || !std::isfinite(value)) {
					return std::nullopt;
				}
				return value;
			};
			auto parseUInt = [](const std::string& v) -> std::optional<std::uint32_t> {
				if (v.empty() || v.front() == '-') return std::nullopt;
				try {
					size_t parsed = 0;
					const unsigned long value = std::stoul(v, &parsed, 10);
					if (parsed != v.size() || value > (std::numeric_limits<std::uint32_t>::max)()) return std::nullopt;
					return static_cast<std::uint32_t>(value);
				} catch (...) {
					return std::nullopt;
				}
			};

			auto warnInvalid = [&]() {
				logger::warn("Ignoring invalid INI value [{}] {}='{}' from {}",
					currentSection, key, val, a_path.string());
			};
			auto assignFloat = [&](float& target) {
				if (auto parsed = parseFloat(val)) target = *parsed; else warnInvalid();
			};
			auto assignBool = [&](bool& target) {
				if (auto parsed = parseBool(val)) target = *parsed; else warnInvalid();
			};
			auto assignUInt = [&](std::uint32_t& target) {
				if (auto parsed = parseUInt(val)) target = *parsed; else warnInvalid();
			};

			if (currentSection == "questlist") {
				if (lowerKey == "fpositionx") assignFloat(questlist::positionX);
				else if (lowerKey == "fpositiony") assignFloat(questlist::positionY);
				else if (lowerKey == "fscale") assignFloat(questlist::scale);
				else if (lowerKey == "fmaxheight") assignFloat(questlist::maxHeight);
				else if (lowerKey == "bshowinexteriors") assignBool(questlist::showInExteriors);
				else if (lowerKey == "bshowininteriors") assignBool(questlist::showInInteriors);
				else if (lowerKey == "bhideincombat") assignBool(questlist::hideInCombat);
				else if (lowerKey == "fwalkingdelaytoshow") assignFloat(questlist::walkingDelayToShow);
				else if (lowerKey == "fjoggingdelaytoshow") assignFloat(questlist::joggingDelayToShow);
				else if (lowerKey == "fsprintingdelaytoshow") assignFloat(questlist::sprintingDelayToShow);
			} else if (currentSection == "compass") {
				if (lowerKey == "foffsetx") assignFloat(compass::offsetX);
				else if (lowerKey == "foffsety") assignFloat(compass::offsetY);
				else if (lowerKey == "fscale") assignFloat(compass::scale);
			} else if (currentSection == "display") {
				if (lowerKey == "busemetricunits") assignBool(display::useMetricUnits);
				else if (lowerKey == "bshowundiscoveredlocationmarkers") assignBool(display::showUndiscoveredLocationMarkers);
				else if (lowerKey == "bundiscoveredmeansunknownmarkers") assignBool(display::undiscoveredMeansUnknownMarkers);
				else if (lowerKey == "bundiscoveredmeansunknowninfo") assignBool(display::undiscoveredMeansUnknownInfo);
				else if (lowerKey == "bshowenemymarkers") assignBool(display::showEnemyMarkers);
				else if (lowerKey == "bshowenemynameundermarker") assignBool(display::showEnemyNameUnderMarker);
				else if (lowerKey == "bshowobjectiveastarget") assignBool(display::showObjectiveAsTarget);
				else if (lowerKey == "bshowotherobjectivescount") assignBool(display::showOtherObjectivesCount);
				else if (lowerKey == "bshowinteriormarkers") assignBool(display::showInteriorMarkers);
				else if (lowerKey == "fangletoshowmarkerdetails") assignFloat(display::angleToShowMarkerDetails);
				else if (lowerKey == "fangletokeepmarkerdetailsshown") assignFloat(display::angleToKeepMarkerDetailsShown);
				else if (lowerKey == "ffocusingdelaytoshow") assignFloat(display::focusingDelayToShow);
			} else if (currentSection == "debug") {
				if (lowerKey == "uloglevel") {
					std::uint32_t rawLevel = static_cast<std::uint32_t>(debug::logLevel);
					assignUInt(rawLevel);
					debug::logLevel = rawLevel <= static_cast<std::uint32_t>(logger::level::off) ?
						static_cast<logger::level>(rawLevel) : logger::level::info;
				}
			}

		}

		logger::info("Read INI settings from {}", a_path.string());
	}

	static void NormalizeSettings()
	{
		// Sanitize values that are consumed directly by Scaleform/math code.
		// Never forward non-finite values into UI transforms or angle calculations.
		auto finiteOr = [](float value, float fallback) { return std::isfinite(value) ? value : fallback; };
		questlist::positionX = finiteOr(questlist::positionX, 0.008F);
		questlist::positionY = finiteOr(questlist::positionY, 0.125F);
		questlist::scale = finiteOr(questlist::scale, 100.0F);
		questlist::maxHeight = finiteOr(questlist::maxHeight, 0.5F);
		questlist::walkingDelayToShow = finiteOr(questlist::walkingDelayToShow, 0.0F);
		questlist::joggingDelayToShow = finiteOr(questlist::joggingDelayToShow, 1.0F);
		questlist::sprintingDelayToShow = finiteOr(questlist::sprintingDelayToShow, 1.5F);
		compass::offsetX = finiteOr(compass::offsetX, 0.0F);
		compass::offsetY = finiteOr(compass::offsetY, 0.0F);
		compass::scale = finiteOr(compass::scale, 100.0F);
		display::angleToShowMarkerDetails = finiteOr(display::angleToShowMarkerDetails, 10.0F);
		display::angleToKeepMarkerDetailsShown = finiteOr(display::angleToKeepMarkerDetailsShown, 35.0F);
		display::focusingDelayToShow = finiteOr(display::focusingDelayToShow, 0.1F);

		display::angleToShowMarkerDetails = std::clamp(display::angleToShowMarkerDetails, 0.0F, 180.0F);
		display::angleToKeepMarkerDetailsShown = std::clamp(display::angleToKeepMarkerDetailsShown, 0.0F, 180.0F);
		display::focusingDelayToShow = std::max(display::focusingDelayToShow, 0.0F);
		questlist::scale = std::max(questlist::scale, 1.0F);
		questlist::maxHeight = std::max(questlist::maxHeight, 0.01F);
		questlist::walkingDelayToShow = std::max(questlist::walkingDelayToShow, 0.0F);
		questlist::joggingDelayToShow = std::max(questlist::joggingDelayToShow, 0.0F);
		questlist::sprintingDelayToShow = std::max(questlist::sprintingDelayToShow, 0.0F);
		compass::scale = std::max(compass::scale, 1.0F);

		const auto rawLogLevel = static_cast<int>(debug::logLevel);
		if (rawLogLevel < static_cast<int>(logger::level::trace) || rawLogLevel > static_cast<int>(logger::level::off)) {
			debug::logLevel = logger::level::info;
		}
		logger::set_level(debug::logLevel, debug::logLevel);
	}

	static void ApplySnapshot(const Snapshot& a_values)
	{
#define CNO_FLOAT(ns, name, section, key, title, minimum, maximum, fallback) ns::name = a_values.ns##_##name;
#define CNO_BOOL(ns, name, section, key, title, fallback) ns::name = a_values.ns##_##name;
#include "SettingsEntries.def"
#undef CNO_FLOAT
#undef CNO_BOOL
		debug::logLevel = static_cast<logger::level>(std::clamp(a_values.logLevel, 0, 6));
		NormalizeSettings();
	}

	void SetPreview(const Snapshot& a_values)
	{
		ApplySnapshot(a_values);
		s_previewActive = true;
	}

	void ClearPreview()
	{
		s_previewActive = false;
	}

	static void ApplySettingsFiles()
	{
#define CNO_FLOAT(ns, name, section, key, title, minimum, maximum, fallback) ns::name = fallback;
#define CNO_BOOL(ns, name, section, key, title, fallback) ns::name = fallback;
#include "SettingsEntries.def"
#undef CNO_FLOAT
#undef CNO_BOOL
		debug::logLevel = logger::level::info;
		ParseIniDirect("Data/SKSE/Plugins/" + s_iniFileName);
		ParseIniDirect(userIni);
		NormalizeSettings();

		logger::info("Settings active: QuestList(X={:.3f}, Y={:.3f}, Scale={:.1f}%, MaxH={:.2f}), Compass(OffX={:.1f}, OffY={:.1f}, Scale={:.1f}%)",
			questlist::positionX, questlist::positionY, questlist::scale, questlist::maxHeight,
			compass::offsetX, compass::offsetY, compass::scale);
	}

	void Reload()
	{
		// A HUD rebuild must keep unsaved menu changes active.
		if (s_previewActive) { return; }
		ApplySettingsFiles();
	}

	void Init(const std::string& a_iniFileName)
	{
		s_iniFileName = a_iniFileName;
		Reload();
	}

	Snapshot CaptureSnapshot()
	{
		Snapshot values;
#define CNO_FLOAT(ns, name, section, key, title, minimum, maximum, fallback) values.ns##_##name = ns::name;
#define CNO_BOOL(ns, name, section, key, title, fallback) values.ns##_##name = ns::name;
#include "SettingsEntries.def"
#undef CNO_FLOAT
#undef CNO_BOOL
		values.logLevel = static_cast<int>(debug::logLevel);
		return values;
	}

	bool SaveSnapshot(const Snapshot& a_values)
	{
		std::ostringstream ini;
		ini.imbue(std::locale::classic());
		ini << std::setprecision(std::numeric_limits<float>::max_digits10);
		std::string_view previousSection;
		auto write = [&](std::string_view section, const char* key, auto value) {
			if (previousSection != section) { ini << '\n' << '[' << section << "]\n"; previousSection = section; }
			ini << key << " = " << value << '\n';
		};
#define CNO_FLOAT(ns, name, section, key, title, minimum, maximum, fallback) \
		if (!std::isfinite(a_values.ns##_##name)) { return false; } \
		write(section, key, a_values.ns##_##name);
#define CNO_BOOL(ns, name, section, key, title, fallback) write(section, key, a_values.ns##_##name ? 1 : 0);
#include "SettingsEntries.def"
#undef CNO_FLOAT
#undef CNO_BOOL
		write("Debug", "uLogLevel", std::clamp(a_values.logLevel, 0, 6));
		const std::filesystem::path destination(userIni);
		std::error_code ec;
		std::filesystem::create_directories(destination.parent_path(), ec);
		if (ec) { return false; }
		wchar_t temporary[MAX_PATH]{};
		if (!GetTempFileNameW(destination.parent_path().c_str(), L"cno", 0, temporary)) { return false; }
		struct TemporaryFile
		{
			const wchar_t* path;
			~TemporaryFile() { DeleteFileW(path); }
		} cleanup{ temporary };
		bool written = false;
		{
			std::ofstream file(std::filesystem::path(temporary), std::ios::binary | std::ios::trunc);
			file << ini.str();
			file.flush();
			file.close();
			written = file.good();
		}
		if (written && MoveFileExW(temporary, destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
			return true;
		}
		return false;
	}
}
