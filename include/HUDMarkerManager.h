#pragma once

#include "RE/H/HUDMarkerManager.h"

#include "Settings.h"

#include "Compass.h"
#include "QuestItemList.h"

namespace CNO
{
	class HUDMarkerManager
	{
	public:
		static HUDMarkerManager* GetSingleton()
		{
			static HUDMarkerManager singleton;

			return &singleton;
		}

		void ProcessQuestMarker(RE::TESQuest* a_quest, RE::BGSInstancedQuestObjective* a_questObjective,
			int a_questAgeIndex, RE::TESObjectREFR* a_marker, std::uint32_t a_markerIcon, std::uint32_t a_markerIndex);

		void ProcessLocationMarker(RE::ExtraMapMarker* a_mapMarker, RE::TESObjectREFR* a_marker,
			std::uint32_t a_markerIndex, RE::HUDMarker::ScaleformData* a_markerData);

		void ProcessEnemyMarker(RE::Character* a_enemy, std::uint32_t a_markerIndex);

		void ProcessPlayerSetMarker(RE::TESObjectREFR* a_marker, std::uint32_t a_markerIndex);

		void SetMarkersExtraInfo();

		void ResetRuntimeState(std::string_view a_reason = {});

	private:

		bool IsTheFocusedMarker(const RE::TESObjectREFR* a_marker) const
		{
			return focusedMarker && a_marker == focusedMarker->ref.get();
		}

		float GetAngleBetween(const RE::PlayerCamera* a_playerCamera, const RE::TESObjectREFR* a_marker) const;

		bool IsPlayerAllyOfFaction(const RE::TESFaction* a_faction) const;

		bool IsPlayerOpponentOfFaction(const RE::TESFaction* a_faction) const;

		std::string GetSideInQuest(RE::QUEST_DATA::Type a_questType) const;

		void LogMarkerIndexDiagnostics(Compass* a_compass);

		std::vector<QuestListEntry> BuildQuestPayload(RE::TESObjectREFR* a_marker,
			const RE::BGSInstancedQuestObjective* a_resolvedObjective, const std::string& a_resolvedText) const;
		void RememberRenderedQuestPayload(RE::TESObjectREFR* a_marker, std::vector<QuestListEntry> a_payload);
		void InvalidateRenderedQuestPayload();

		float timePreFocusingMarker = 0.0F;
		float timeFocusingMarker = 0.0F;

		std::vector<Compass::Marker> facedMarkers;
		RE::NiPointer<RE::TESObjectREFR> preFocusedMarker;
		std::optional<Compass::Marker> focusedMarker;

		std::unordered_map<RE::TESObjectREFR*, std::unordered_map<RE::TESQuest*, QuestItem>> questItems;
		std::unordered_map<RE::TESObjectREFR*, QuestItem> miscQuestItem;

		RE::TESObjectREFR* renderedQuestPayloadMarker = nullptr;
		std::vector<QuestListEntry> renderedQuestPayload;
		bool renderedQuestPayloadValid = false;

		bool loggedMarkerCountMismatch = false;
		bool loggedFocusedMarkerIndexMismatch = false;
		bool loggedFocusedMarkerClipMismatch = false;

		RE::PlayerCharacter* player = nullptr;

		static const RE::TESFaction* LookupFaction(RE::FormID a_formID)
		{
			if (auto* form = RE::TESForm::LookupByID(a_formID)) {
				return form->As<RE::TESFaction>();
			}
			return nullptr;
		}

	};
}
