#include "HUDMarkerManager.h"

#include "RE/B/BSTimer.h"

#include "RE/I/IMenu.h"

#include "NND/NPCNameProvider.h"
#include "utils/QuestText.h"
#include "utils/MarkerFocus.h"

namespace CNO
{
	namespace
	{
		std::string ResolveQuestMarkerDescription(const Compass::Marker& a_marker,
			const RE::BGSInstancedQuestObjective* a_objective)
		{
			if (settings::display::showObjectiveAsTarget) {
				return util::GetObjectiveDisplayText(a_objective);
			}
			if (auto* character = a_marker.ref->As<RE::Character>()) {
				return NND::NPCNameProvider::GetSingleton()->GetName(character);
			}
			if (a_marker.ref->GetFormType() == RE::FormType::Reference) {
				if (const auto linkedDoor = a_marker.ref->extraList.GetTeleportLinkedDoor().get()) {
					if (auto* cell = linkedDoor->GetParentCell(); cell && cell->IsInteriorCell()) {
						if (const char* name = cell->GetName(); name && *name) {
							return name;
						}
					}
					if (auto* world = linkedDoor->GetWorldspace()) {
						if (const char* name = world->GetName()) {
							return name;
						}
					}
				}
			}
			return {};
		}
	}

	void HUDMarkerManager::ProcessQuestMarker(RE::TESQuest* a_quest, RE::BGSInstancedQuestObjective* a_questObjective,
											  int a_questAgeIndex, RE::TESObjectREFR* a_marker, std::uint32_t a_markerIcon, std::uint32_t a_markerIndex)
	{
		auto* camera = RE::PlayerCamera::GetSingleton();
		if (!a_quest || !a_questObjective || !a_marker || !camera) {
			return;
		}

		float angleToPlayerCamera = GetAngleBetween(camera, a_marker);

		if ((IsTheFocusedMarker(a_marker) && angleToPlayerCamera < settings::display::angleToKeepMarkerDetailsShown) ||
			angleToPlayerCamera < settings::display::angleToShowMarkerDetails)
		{
			const auto entry = std::ranges::find_if(facedMarkers, [a_marker](const auto& a_candidate) {
				return a_candidate.ref.get() == a_marker;
			});
			if (entry == facedMarkers.end()) {
				auto& marker = facedMarkers.emplace_back(a_marker, angleToPlayerCamera, a_markerIndex, "");
				marker.primaryQuestObjective = a_questObjective;
			}

			RE::QUEST_DATA::Type questType = a_quest->GetType();

			auto* frameOffsets = RE::HUDMarker::FrameOffsets::GetSingleton();
			bool isInSameLocation = frameOffsets && a_markerIcon == frameOffsets->quest;

			QuestItem* questItem;

			if (questType == RE::QUEST_DATA::Type::kMiscellaneous)
			{
				questItem = &miscQuestItem.try_emplace(a_marker, questType, false,
					std::vector<RE::BGSInstancedQuestObjective*>{}, a_questAgeIndex).first->second;
			}
			else
			{
				questItem = &questItems[a_marker].try_emplace(a_quest, questType, false,
					std::vector<RE::BGSInstancedQuestObjective*>{}, a_questAgeIndex).first->second;
			}
			questItem->isInSameLocation = questItem->isInSameLocation || isInSameLocation;
			questItem->ageIndex = std::max(questItem->ageIndex, a_questAgeIndex);

			// The engine may call AddMarker more than once for the same instanced
			// objective when it has multiple targets. De-duplicate by the instanced
			// objective identity only; different radiant instances may share the same
			// base BGSQuestObjective and must not be collapsed.
			if (std::ranges::find(questItem->objectives, a_questObjective) == questItem->objectives.end())
			{
				questItem->objectives.push_back(a_questObjective);
			}
		}
	}

	void HUDMarkerManager::ProcessLocationMarker(RE::ExtraMapMarker* a_mapMarker, RE::TESObjectREFR* a_marker,
												 std::uint32_t a_markerIndex, RE::HUDMarker::ScaleformData* a_markerData)
	{
		auto* camera = RE::PlayerCamera::GetSingleton();
		if (!a_mapMarker || !a_mapMarker->mapData || !a_marker || !camera) {
			return;
		}

		float angleToPlayerCamera = GetAngleBetween(camera, a_marker);

		bool isDiscoveredLocation = a_mapMarker->mapData->flags.all(RE::MapMarkerData::Flag::kVisible);

		if ((IsTheFocusedMarker(a_marker) && angleToPlayerCamera < settings::display::angleToKeepMarkerDetailsShown) ||
			angleToPlayerCamera < settings::display::angleToShowMarkerDetails)
		{
			// Keep undiscovered locations in the focus pipeline so their distance/height
			// can still be shown. Unknown-info mode hides only the name.
			std::string_view locationDescription{};
			if (isDiscoveredLocation || !settings::display::undiscoveredMeansUnknownInfo) {
				if (const auto* name = a_mapMarker->mapData->locationName.GetFullName()) {
					locationDescription = name;
				}
			}

			facedMarkers.emplace_back(a_marker, angleToPlayerCamera, a_markerIndex, locationDescription);
		}

		if (auto* compass = Compass::GetSingleton();
			!isDiscoveredLocation && settings::display::undiscoveredMeansUnknownMarkers &&
			compass && compass->SupportsCNOFunctions())
		{
			// AddMarker has already copied the input ScaleformData into the manager buffer.
			// Update that engine-owned slot (the original CNO behaviour), not the input
			// temporary.  The explicit index check prevents an under/overflow write.
			if (auto* manager = RE::HUDMarkerManager::GetSingleton(); manager && a_markerIndex < 49) {
				manager->scaleformMarkerData[a_markerIndex].icon.SetNumber(0);
			} else if (a_markerData) {
				a_markerData->icon.SetNumber(0);
			}
		}
	}

	void HUDMarkerManager::ProcessEnemyMarker(RE::Character* a_enemy, std::uint32_t a_markerIndex)
	{
		auto* camera = RE::PlayerCamera::GetSingleton();
		if (!a_enemy || !camera) {
			return;
		}

		float angleToPlayerCamera = GetAngleBetween(camera, a_enemy);

		if ((IsTheFocusedMarker(a_enemy) && angleToPlayerCamera < settings::display::angleToKeepMarkerDetailsShown) ||
			angleToPlayerCamera < settings::display::angleToShowMarkerDetails)
		{
			std::string enemyName = settings::display::showEnemyNameUnderMarker ?
				NND::NPCNameProvider::GetSingleton()->GetName(a_enemy) : std::string{};

			facedMarkers.emplace_back(a_enemy, angleToPlayerCamera, a_markerIndex, enemyName);
		}
	}

	void HUDMarkerManager::ProcessPlayerSetMarker(RE::TESObjectREFR* a_marker, std::uint32_t a_markerIndex)
	{
		auto* camera = RE::PlayerCamera::GetSingleton();
		if (!a_marker || !camera) {
			return;
		}

		float angleToPlayerCamera = GetAngleBetween(camera, a_marker);

		if ((IsTheFocusedMarker(a_marker) && angleToPlayerCamera < settings::display::angleToKeepMarkerDetailsShown) ||
			angleToPlayerCamera < settings::display::angleToShowMarkerDetails)
		{
			facedMarkers.emplace_back(a_marker, angleToPlayerCamera, a_markerIndex, "");
		}
	}

	void HUDMarkerManager::ResetRuntimeState(std::string_view a_reason)
	{
		timePreFocusingMarker = 0.0F;
		timeFocusingMarker = 0.0F;

		facedMarkers.clear();
		preFocusedMarker = nullptr;
		focusedMarker.reset();
		questItems.clear();
		miscQuestItem.clear();
		InvalidateRenderedQuestPayload();

		player = nullptr;

		// Diagnostics are intentionally once-per-runtime-lifecycle so a genuine mismatch
		// remains visible after a save/load or HUD reconstruction without log spam.
		loggedMarkerCountMismatch = false;
		loggedFocusedMarkerIndexMismatch = false;
		loggedFocusedMarkerClipMismatch = false;

		if (a_reason.empty()) {
			logger::info("Reset CNO marker runtime state");
		} else {
			logger::info("Reset CNO marker runtime state: {}", a_reason);
		}
	}

	std::vector<QuestListEntry> HUDMarkerManager::BuildQuestPayload(RE::TESObjectREFR* a_marker,
		const RE::BGSInstancedQuestObjective* a_resolvedObjective, const std::string& a_resolvedText) const
	{
		std::vector<QuestListEntry> payload;
		auto append = [&](const RE::TESQuest* a_quest, const QuestItem& a_item) {
			auto& entry = payload.emplace_back(QuestListEntry{
				a_quest ? a_quest->GetFormID() : 0, a_item.type, {},
				a_quest ? GetSideInQuest(a_item.type) : std::string{},
				a_item.isInSameLocation, a_item.ageIndex, {}
			});
			if (a_quest) {
				RE::BSString title = a_quest->GetFullName();
				util::ReplaceTagsInQuestText(&title, a_quest, a_quest->currentInstanceID);
				if (const char* name = title.c_str()) {
					entry.name = name;
				}
			} else {
				entry.name = "$MISCELLANEOUS";
			}

			entry.objectives.reserve(a_item.objectives.size());
			for (const auto* objective : a_item.objectives) {
				auto text = objective == a_resolvedObjective ? a_resolvedText : util::GetObjectiveDisplayText(objective);
				if (!text.empty() && std::ranges::find(entry.objectives, text) == entry.objectives.end()) {
					entry.objectives.push_back(std::move(text));
				}
			}
		};

		if (auto quests = questItems.find(a_marker); quests != questItems.end()) {
			payload.reserve(quests->second.size() + 1);
			for (const auto& [quest, item] : quests->second) {
				append(quest, item);
			}
			std::ranges::sort(payload, {}, &QuestListEntry::quest);
		}
		if (auto misc = miscQuestItem.find(a_marker); misc != miscQuestItem.end()) {
			append(nullptr, misc->second);
		}
		return payload;
	}

	void HUDMarkerManager::RememberRenderedQuestPayload(
		RE::TESObjectREFR* a_marker, std::vector<QuestListEntry> a_payload)
	{
		renderedQuestPayloadMarker = a_marker;
		renderedQuestPayload = std::move(a_payload);
		renderedQuestPayloadValid = true;
	}

	void HUDMarkerManager::InvalidateRenderedQuestPayload()
	{
		renderedQuestPayloadMarker = nullptr;
		renderedQuestPayload.clear();
		renderedQuestPayloadValid = false;
	}

	void HUDMarkerManager::SetMarkersExtraInfo()
	{
		// These are engine singletons, but refreshing the pointers here avoids
		// permanently caching null values if CNO is touched unusually early.
		player = RE::PlayerCharacter::GetSingleton();
		auto* timeManager = RE::BSTimer::GetSingleton();

		auto* compass = Compass::GetSingleton();
		auto* questItemList = QuestItemList::GetSingleton();
		const bool questListReady = questItemList && questItemList->IsReady() &&
			questItemList->HasMember("AddQuest") && questItemList->HasMember("RemoveAllQuests");
		if (!compass || !compass->IsReady() || !player || !RE::PlayerCamera::GetSingleton() || !timeManager) {
			// The compass is the core integration point. The quest list is optional in
			// universal-HUD mode: a skin may move/remove that overlay while still
			// exposing a perfectly usable compass. Do not disable focused-marker data
			// just because the auxiliary quest list cannot be resolved.
			facedMarkers.clear();
			questItems.clear();
			miscQuestItem.clear();
			InvalidateRenderedQuestPayload();
			return;
		}

		const auto realDelta = timeManager->realTimeDelta;
		const float delta = std::isfinite(realDelta) && realDelta > 0.0F ? realDelta : 0.0F;
		const bool focusChanged = util::UpdateMarkerFocus(std::span<Compass::Marker>(facedMarkers), focusedMarker,
			preFocusedMarker, timePreFocusingMarker, delta, settings::display::focusingDelayToShow);
		const auto* primaryObjective = focusedMarker ? std::exchange(focusedMarker->primaryQuestObjective, nullptr) : nullptr;
		const auto* resolvedObjective = settings::display::showObjectiveAsTarget ? primaryObjective : nullptr;
		if (primaryObjective) {
			focusedMarker->description = ResolveQuestMarkerDescription(*focusedMarker, primaryObjective);
		}

		if (focusChanged)
		{
			compass->UnfocusMarker();
			timeFocusingMarker = 0.0F;
		}
		else if (focusedMarker)
		{
			timeFocusingMarker += delta;
		}

		bool isFocusedQuestMarker = false;

		if (focusedMarker)
		{
			std::string descriptionWithCount;

			const auto regular = questItems.find(focusedMarker->ref.get());
			const auto misc = miscQuestItem.find(focusedMarker->ref.get());
			isFocusedQuestMarker = regular != questItems.end() || misc != miscQuestItem.end();

			if (settings::display::showObjectiveAsTarget && settings::display::showOtherObjectivesCount && isFocusedQuestMarker)
			{
				std::size_t objectivesCount = 0;
				if (regular != questItems.end()) {
					for (const auto& entry : regular->second) {
						objectivesCount += entry.second.objectives.size();
					}
				}
				if (misc != miscQuestItem.end()) {
					objectivesCount += misc->second.objectives.size();
				}
				if (objectivesCount > 1) {
					descriptionWithCount = focusedMarker->description + " (+" + std::to_string(objectivesCount - 1) + ")";
				}
			}

			const auto& description = descriptionWithCount.empty() ? focusedMarker->description : descriptionWithCount;
			const auto playerPosition = util::GetRealPosition(player);
			const auto markerPosition = util::GetRealPosition(focusedMarker->ref.get());
			compass->SetFocusedMarkerInfo(description, playerPosition.GetDistance(markerPosition),
				markerPosition.z - playerPosition.z, focusedMarker->index);

			if (focusChanged)
			{
				compass->FocusMarker(focusedMarker->index);
			}

			compass->UpdateFocusedMarker();
		}

		if (focusChanged && focusedMarker) {
			LogMarkerIndexDiagnostics(compass);
		}

		RE::ActorState* playerState = player->AsActorState();
		if (!playerState) {
			facedMarkers.clear();
			questItems.clear();
			miscQuestItem.clear();
			InvalidateRenderedQuestPayload();
			return;
		}

		RE::TESObjectREFR* currentMarker = nullptr;
		if (questListReady && isFocusedQuestMarker &&
			questItemList->CanBeDisplayed(player->GetParentCell(), player->IsInCombat())) {
			const auto speed = playerState->DoGetMovementSpeed();
			const auto delay = speed < player->GetWalkSpeed() ? settings::questlist::walkingDelayToShow :
				speed < player->GetJogSpeed() ? settings::questlist::joggingDelayToShow :
				settings::questlist::sprintingDelayToShow;
			if (timeFocusingMarker >= delay) {
				currentMarker = focusedMarker->ref.get();
			}
		}

		auto currentPayload = currentMarker ?
			BuildQuestPayload(currentMarker, resolvedObjective, focusedMarker->description) : std::vector<QuestListEntry>{};

		if (!questListReady) {
			InvalidateRenderedQuestPayload();
		} else if (!renderedQuestPayloadValid || renderedQuestPayloadMarker != currentMarker ||
			renderedQuestPayload != currentPayload) {
			bool rendered = questItemList->RemoveAllQuests();
			if (rendered) {
				for (const auto& quest : currentPayload) {
					if (!questItemList->AddQuest(quest)) {
						rendered = false;
						break;
					}
					if (!quest.side.empty()) { questItemList->SetQuestSide(quest.side); }
					// Initialize each clip before the next ActionScript call attaches a quest.
					if (auto* movie = questItemList->GetMovieView()) { movie->Advance(0.0F); }
				}
			}
			if (rendered) {
				RememberRenderedQuestPayload(currentMarker, std::move(currentPayload));
			} else {
				InvalidateRenderedQuestPayload();
			}
		}

		if (currentMarker && renderedQuestPayloadValid) {
			questItemList->ShowAllQuests();
			questItemList->Update();
		}

		facedMarkers.clear();
		questItems.clear();
		miscQuestItem.clear();
	}

	void HUDMarkerManager::LogMarkerIndexDiagnostics(Compass* a_compass)
	{
		if (!a_compass || !a_compass->IsReady()) {
			return;
		}

		auto* movie = a_compass->GetMovieView();
		auto hud = HUDDiscovery::FindHUDRoot(movie, a_compass);
		if (!movie || !hud || !hud->IsUsable()) {
			return;
		}

		RE::GFxValue markerList;
		if (!static_cast<RE::GFxValue&>(*hud).GetMember("CompassMarkerList", &markerList) || !markerList.IsArray()) {
			return;
		}

		const std::uint32_t visibleMarkerCount = markerList.GetArraySize();
		if (auto* engineManager = RE::HUDMarkerManager::GetSingleton();
			engineManager && engineManager->currentMarkerIndex <= 49 &&
			engineManager->currentMarkerIndex != visibleMarkerCount && !loggedMarkerCountMismatch)
		{
			loggedMarkerCountMismatch = true;
			logger::warn(
				"Marker-index diagnostic: engine marker count ({}) differs from CompassMarkerList size ({}) at '{}'",
				engineManager->currentMarkerIndex, visibleMarkerCount, a_compass->GetActivePath());
		}

		if (!focusedMarker) {
			return;
		}

		if (focusedMarker->index >= visibleMarkerCount) {
			if (!loggedFocusedMarkerIndexMismatch) {
				loggedFocusedMarkerIndexMismatch = true;
				logger::warn(
					"Marker-index diagnostic: focused marker index {} is outside CompassMarkerList size {} at '{}'",
					focusedMarker->index, visibleMarkerCount, a_compass->GetActivePath());
			}
			return;
		}

		// After SetFocusedMarkerInfo/UpdateFocusedMarker, the focused clip should refer
		// to the movie clip stored by the same CompassMarkerList entry. Do not repair a
		// mismatch here; this is diagnostics only so the stable marker behaviour remains
		// untouched.
		RE::GFxValue markerEntry, expectedMovie, focusedMovie;
		RE::GFxValue focusedInstance = a_compass->GetMember("FocusedMarkerInstance");
		if (markerList.GetElement(focusedMarker->index, &markerEntry) && markerEntry.IsObject() &&
			markerEntry.GetMember("movie", &expectedMovie) && expectedMovie.IsDisplayObject() &&
			focusedInstance.IsObject() && focusedInstance.GetMember("Movie", &focusedMovie) && focusedMovie.IsDisplayObject() &&
			!(expectedMovie == focusedMovie) && !loggedFocusedMarkerClipMismatch)
		{
			loggedFocusedMarkerClipMismatch = true;
			logger::warn(
				"Marker-index diagnostic: focused Scaleform clip does not match CompassMarkerList[{}] at '{}'",
				focusedMarker->index, a_compass->GetActivePath());
		}
	}

	float HUDMarkerManager::GetAngleBetween(const RE::PlayerCamera* a_playerCamera,
											const RE::TESObjectREFR* a_marker) const
	{
		float angleToPlayerCameraInRadians = util::GetAngleBetween(a_playerCamera, a_marker);
		float angleToPlayerCamera = util::RadiansToDegrees(angleToPlayerCameraInRadians);

		if (angleToPlayerCamera > 180.0F)
			angleToPlayerCamera = 360.0F - angleToPlayerCamera;

		return angleToPlayerCamera;
	}

	bool HUDMarkerManager::IsPlayerAllyOfFaction(const RE::TESFaction* a_faction) const
	{
		if (!player || !a_faction) {
			return false;
		}

		if (player->IsInFaction(a_faction)) 
		{
			return true;
		}

		return player->VisitFactions([a_faction](RE::TESFaction* a_visitedFaction, std::int8_t a_rank) -> bool
		{
			if (a_visitedFaction == a_faction && a_rank > 0)
			{
				return true;
			}

			if (!a_visitedFaction) {
				return false;
			}

			for (RE::GROUP_REACTION* reactionToFaction : a_visitedFaction->reactions)
			{
				if (!reactionToFaction || !reactionToFaction->form) {
					continue;
				}
				auto relatedFaction = reactionToFaction->form->As<RE::TESFaction>();
				if (relatedFaction == a_faction && reactionToFaction->fightReaction >= RE::FIGHT_REACTION::kAlly)
				{
					return true;
				}
			}

			return false;
		});
	}

	bool HUDMarkerManager::IsPlayerOpponentOfFaction(const RE::TESFaction* a_faction) const
	{
		if (!player || !a_faction) {
			return false;
		}

		return player->VisitFactions([a_faction](RE::TESFaction* a_visitedFaction, std::int8_t a_rank) -> bool
		{
			if (a_visitedFaction == a_faction && a_rank < 0)
			{
				return true;
			}

			if (!a_visitedFaction) {
				return false;
			}

			for (RE::GROUP_REACTION* reactionToFaction : a_visitedFaction->reactions)
			{
				if (!reactionToFaction || !reactionToFaction->form) {
					continue;
				}
				auto relatedFaction = reactionToFaction->form->As<RE::TESFaction>();
				if (relatedFaction == a_faction && reactionToFaction->fightReaction == RE::FIGHT_REACTION::kEnemy)
				{
					return true;
				}
			}

			return false;
		});
	}

	std::string HUDMarkerManager::GetSideInQuest(RE::QUEST_DATA::Type a_questType) const
	{
		if (!player) {
			return {};
		}

		// Resolve factions lazily. Constructing this singleton before kDataLoaded must
		// not permanently cache null pointers for Skyrim/Dawnguard forms.
		switch (a_questType)
		{
		case RE::QUEST_DATA::Type::kCivilWar: {
			const auto* imperialLegionFaction = LookupFaction(0x0002BF9A);
			const auto* stormCloaksFaction = LookupFaction(0x00028849);
			const auto* sonsOfSkyrimFaction = LookupFaction(0x0002BF9B);
			if (IsPlayerAllyOfFaction(sonsOfSkyrimFaction) || IsPlayerAllyOfFaction(stormCloaksFaction) ||
				IsPlayerOpponentOfFaction(imperialLegionFaction))
			{
				return "StormCloaks";
			}
			return "ImperialLegion";
		}
		case RE::QUEST_DATA::Type::kDLC01_Vampire: {
			const auto* dawnGuardFaction = LookupFaction(0x02014217);
			const auto* vampireFaction = LookupFaction(0x02003376);
			if (player->HasKeywordString("Vampire") || IsPlayerAllyOfFaction(vampireFaction) ||
				IsPlayerOpponentOfFaction(dawnGuardFaction))
			{
				return "Vampires";
			}
			return "Dawnguard";
		}
		default:
			break;
		}

		return {};
	}
}
