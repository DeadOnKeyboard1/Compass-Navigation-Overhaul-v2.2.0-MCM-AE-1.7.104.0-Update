#include "Settings.h"
#include "SettingsMenu.h"
#include "SettingsSnapshot.h"

#include "REX/W32.h"

#include "IUI/API.h"
#include "NND/NPCNameProvider.h"

#include "Compass.h"
#include "HUDDiscovery.h"
#include "HUDMarkerManager.h"
#include "QuestItemList.h"

#include "Hooks.h"

#undef GetModuleHandle

const SKSE::LoadInterface* skse;

void InfinityUIMessageListener(SKSE::MessagingInterface::Message* a_msg);

namespace
{
	using CoMAP = hooks::compat::MapMarkerFramework;

	RE::GFxMovieView* patchingMovie = nullptr;
	std::optional<IUI::GFxDisplayObject> patchedCompass;

	void ClearCoMAPCandidate()
	{
		CoMAP::BindCompassMovie(nullptr, nullptr);
		patchedCompass.reset();
	}

	void LogCompatibilityReport(RE::GFxMovieView* a_movie, std::string_view a_movieUrl)
	{
		auto* compass = CNO::Compass::GetSingleton();
		auto* questList = QuestItemList::GetSingleton();
		const bool compassReady = compass && compass->IsReady();
		const bool questListReady = questList && questList->IsReady();
		const int compassScore = compassReady ?
			CNO::HUDDiscovery::CompassScore(static_cast<const RE::GFxValue&>(*compass)) : 0;
		const int questScore = questListReady ?
			CNO::HUDDiscovery::QuestItemListScore(static_cast<const RE::GFxValue&>(*questList)) : 0;
		const bool fullCNOApi = compassReady && compass->SupportsCNOFunctions();

		bool hudRootFound = false;
		if (compassReady) {
			hudRootFound = CNO::HUDDiscovery::FindHUDRoot(a_movie, compass).has_value();
		} else {
			hudRootFound = CNO::HUDDiscovery::FindHUDRoot(a_movie).has_value();
		}

		std::string_view mode = !compassReady ? "no-compass" : (fullCNOApi ? "full" : "layout-only");
		logger::info(
			"CNO Compatibility Report: movie='{}', mode={}, compass='{}' score={}, fullCNOAPI={}, questList='{}' score={}, HUDRoot={}, InfinityUI=yes, CoMAPCompat={}",
			a_movieUrl,
			mode,
			compassReady ? compass->GetActivePath() : std::string("<none>"),
			compassScore,
			fullCNOApi ? "yes" : "no",
			questListReady ? questList->GetActivePath() : std::string("<none>"),
			questScore,
			hudRootFound ? "yes" : "no",
			hooks::compat::MapMarkerFramework::pluginInfo ? "yes" : "no");

		if (!compassReady) {
			return;
		}

		RE::GFxValue holder = compass->GetMember("_parent");
		if (!holder.IsDisplayObject()) {
			logger::info("CNO Compatibility Report: native holder baseline unavailable (no display-object parent)");
			return;
		}

		RE::GFxValue x, y, sx, sy;
		const bool hasBaseline =
			holder.GetMember("__CNO_BaseX", &x) && x.IsNumber() && std::isfinite(x.GetNumber()) &&
			holder.GetMember("__CNO_BaseY", &y) && y.IsNumber() && std::isfinite(y.GetNumber()) &&
			holder.GetMember("__CNO_BaseScaleX", &sx) && sx.IsNumber() && std::isfinite(sx.GetNumber()) &&
			holder.GetMember("__CNO_BaseScaleY", &sy) && sy.IsNumber() && std::isfinite(sy.GetNumber());
		if (hasBaseline) {
			logger::info("CNO Compatibility Report: native holder baseline pos({:.1f},{:.1f}) scale=({:.1f}%, {:.1f}%)",
				x.GetNumber(), y.GetNumber(), sx.GetNumber(), sy.GetNumber());
		} else {
			logger::info("CNO Compatibility Report: native holder baseline not stored");
		}
	}
}


static void RefreshLayout()
{
	if (auto questList = QuestItemList::GetSingleton(); questList && questList->IsReady())
	{
		questList->UpdateLayout();
	}
	if (auto compass = CNO::Compass::GetSingleton(); compass && compass->IsReady())
	{
		compass->UpdateLayout();
	}
	settings_menu::SyncFromGame();
}

void TriggerLayoutRefresh()
{
	settings::Reload();
	RefreshLayout();
}

bool PostSettingsTask(std::function<void()> a_task)
{
	if (const auto task = SKSE::GetTaskInterface()) {
		task->AddTask(std::move(a_task));
		return true;
	}
	return false;
}

void RefreshPreviewLayout(const settings::Snapshot& a_previous)
{
	const auto current = settings::CaptureSnapshot();
	if (auto* compass = CNO::Compass::GetSingleton(); compass && compass->IsReady()) {
		if (a_previous.compass_offsetX != current.compass_offsetX ||
			a_previous.compass_offsetY != current.compass_offsetY ||
			a_previous.compass_scale != current.compass_scale) {
			compass->UpdateLayout();
		} else if (a_previous.display_useMetricUnits != current.display_useMetricUnits) {
			compass->SetUnits(current.display_useMetricUnits);
		}
	}
	if (auto* list = QuestItemList::GetSingleton(); list && list->IsReady()) {
		if (a_previous.questlist_positionX != current.questlist_positionX ||
			a_previous.questlist_positionY != current.questlist_positionY ||
			a_previous.questlist_scale != current.questlist_scale ||
			a_previous.questlist_maxHeight != current.questlist_maxHeight) {
			list->UpdateLayout();
		}
	}
}

void SKSEMessageListener(SKSE::MessagingInterface::Message* a_msg)
{
	if (!a_msg)
	{
		return;
	}

	if (a_msg->type == SKSE::MessagingInterface::kDataLoaded)
	{
		hooks::compat::AlternatePerspective::OnDataLoaded();
		TriggerLayoutRefresh();
		settings_menu::Register();
	}
	else if (a_msg->type == SKSE::MessagingInterface::kPreLoadGame)
	{
		// Drop raw quest/marker references before the old save is torn down.
		CNO::HUDMarkerManager::GetSingleton()->ResetRuntimeState("pre-load game");
	}
	else if (a_msg->type == SKSE::MessagingInterface::kPostLoadGame || a_msg->type == SKSE::MessagingInterface::kNewGame)
	{
		CNO::HUDMarkerManager::GetSingleton()->ResetRuntimeState(
			a_msg->type == SKSE::MessagingInterface::kNewGame ? "new game" : "post-load game");
		TriggerLayoutRefresh();
	}

	// If all plugins have been loaded
	if (a_msg->type == SKSE::MessagingInterface::kPostLoad) 
	{
		if (SKSE::GetMessagingInterface()->RegisterListener("InfinityUI", InfinityUIMessageListener)) 
		{
			logger::info("Successfully registered for Infinity UI messages!");
		}
		else 
		{
			logger::error("Infinity UI installation not detected. Please, download it from https://www.nexusmods.com/skyrimspecialedition/mods/74483");
		}

		NND::NPCNameProvider::GetSingleton()->RequestAPI();

		const SKSE::PluginInfo* mapMarkerFrameworkPluginInfo = skse->GetPluginInfo("MapMarkerFramework");

		if (mapMarkerFrameworkPluginInfo && mapMarkerFrameworkPluginInfo->version < 0x02020000)
		{
			logger::info("CoMAP detected. Loading compatibility patch...");
			if (hooks::compat::MapMarkerFramework::Install(REX::W32::GetModuleHandleA("MapMarkerFramework.dll"))) {
				hooks::compat::MapMarkerFramework::pluginInfo = mapMarkerFrameworkPluginInfo;
				logger::info("Successfully loaded compatibility patch for CoMAP!");
			} else {
				logger::warn("CoMAP compatibility patch was not installed; CNO will continue without that integration");
			}
		}
	}
}

void InfinityUIMessageListener(SKSE::MessagingInterface::Message* a_msg)
{
	if (!a_msg || !a_msg->sender || std::string_view(a_msg->sender) != "InfinityUI")
	{
		return;
	}

	if (auto message = IUI::API::TranslateAs<IUI::API::Message>(a_msg)) 
	{
		if (!message->movie) {
			logger::warn("InfinityUI message did not provide a movie; ignoring it");
			return;
		}
		auto* movieDef = message->movie->GetMovieDef();
		const char* url = movieDef ? movieDef->GetFileURL() : nullptr;
		const std::string_view movieUrl = url ? url : "";
		constexpr std::string_view hudName = "hudmenu";
		bool isHUDMovie = !std::ranges::search(movieUrl, hudName, [](char a_character, char a_expected) {
			if (a_character >= 'A' && a_character <= 'Z') { a_character += 'a' - 'A'; }
			return a_character == a_expected;
		}).empty();
		if (!isHUDMovie) {
			if (auto* ui = RE::UI::GetSingleton()) {
				if (auto hudMenu = ui->GetMenu<RE::HUDMenu>(); hudMenu && hudMenu->uiMovie.get() == message->movie) {
					isHUDMovie = true;
				}
			}
		}
		if (!isHUDMovie) {
			return;
		}

		const auto type = a_msg->type;
		using Type = IUI::API::Message::Type;
		if (type == Type::kStartLoadInstances) {
			CNO::HUDMarkerManager::GetSingleton()->ResetRuntimeState("InfinityUI HUD rebuild");
			CNO::Compass::InvalidateSingleton();
			QuestItemList::InvalidateSingleton();
			ClearCoMAPCandidate();
			patchingMovie = message->movie;
			logger::info("Started loading HUD patches; invalidated cached Scaleform instances");
			return;
		}

		if (type == Type::kPostInitExtensions) {
			if (!IUI::API::TranslateAs<IUI::API::PostInitExtensionsMessage>(a_msg) || patchingMovie) {
				return;
			}
			auto* questList = QuestItemList::GetSingleton();
			if (questList && questList->IsReady() && questList->GetMovieView() == message->movie) {
				questList->AddToHudElements();
				questList->UpdateLayout();
				logger::debug("QuestItemList added to HUD elements");
			}
			return;
		}

		if (message->movie != patchingMovie) {
			return;
		}

		switch (type) {
		case Type::kPostPatchInstance:
			if (const auto* patched = IUI::API::TranslateAs<IUI::API::PostPatchInstanceMessage>(a_msg);
				CoMAP::pluginInfo && patched && CNO::HUDDiscovery::LooksLikeCompass(patched->newInstance)) {
				const auto& instance = patched->newInstance;
				if (CNO::HUDDiscovery::CompassScore(instance) >= CNO::HUDDiscovery::QuestItemListScore(instance)) {
					ClearCoMAPCandidate();
					if (patched->newInstanceMovieDef) {
						patchedCompass.emplace(instance, message->movie);
						CoMAP::BindCompassMovie(message->movie, patched->newInstanceMovieDef);
					}
				}
			}
			break;
		case Type::kAbortPatchInstance:
			if (const auto* aborted = IUI::API::TranslateAs<IUI::API::AbortPatchInstanceMessage>(a_msg);
				aborted && patchedCompass && static_cast<const RE::GFxValue&>(*patchedCompass) == aborted->originalValue) {
				ClearCoMAPCandidate();
			}
			break;
		case Type::kFinishLoadInstances: {
			patchingMovie = nullptr;
			if (!IUI::API::TranslateAs<IUI::API::FinishLoadInstancesMessage>(a_msg)) {
				ClearCoMAPCandidate();
				logger::warn("InfinityUI FinishLoadInstances message was incomplete; HUD bindings are unavailable");
				break;
			}

			const auto finalCompass = CNO::HUDDiscovery::FindCompass(message->movie);
			if (!patchedCompass || !CNO::HUDDiscovery::IsSameObject(finalCompass, *patchedCompass)) {
				ClearCoMAPCandidate();
			} else {
				patchedCompass.reset();
			}

			if (finalCompass) {
				CNO::Compass::InitSingleton(finalCompass->object, finalCompass->path);
				CNO::Compass::GetSingleton()->SetupMod();
				logger::info("Universal HUD detection bound compass '{}' (score={})", finalCompass->path, finalCompass->score);
			} else {
				logger::warn("Universal HUD detection could not identify a compass instance; CNO will leave this HUD untouched");
			}

			if (auto finalQuestList = CNO::HUDDiscovery::FindQuestItemList(message->movie)) {
				QuestItemList::InitSingleton(finalQuestList->object, finalQuestList->path);
				logger::info("Universal HUD detection bound quest list '{}' (score={})", finalQuestList->path, finalQuestList->score);
			} else {
				logger::info("No CNO quest-list overlay detected; focused compass functionality remains active without it");
			}

			RefreshLayout();
			LogCompatibilityReport(message->movie, movieUrl);
			logger::info("Finished loading HUD patches");
			break;
		}
		default:
			break;
		}
	}
}
