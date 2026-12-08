#pragma once

#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <utility>

namespace util
{
	template <class Marker>
	bool UpdateMarkerFocus(std::span<Marker> a_markers, std::optional<Marker>& a_focused,
		decltype(Marker::ref)& a_pendingRef, float& a_pendingTime, float a_delta, float a_delay)
	{
		Marker* closest = nullptr;
		Marker* current = nullptr;
		float closestAngle = (std::numeric_limits<float>::max)();
		for (auto& marker : a_markers) {
			if (!marker.ref || !std::isfinite(marker.angleToPlayerCamera)) {
				continue;
			}
			if (marker.angleToPlayerCamera < closestAngle) {
				closest = &marker;
				closestAngle = marker.angleToPlayerCamera;
			}
			if (!current && a_focused && a_focused->ref == marker.ref) {
				current = &marker;
			}
		}

		const decltype(Marker::ref) noCandidate{};
		const auto& candidateRef = closest ? closest->ref : noCandidate;
		if (candidateRef != a_pendingRef) {
			a_pendingRef = candidateRef;
			a_pendingTime = 0.0F;
		} else if (closest && std::isfinite(a_delta) && a_delta > 0.0F) {
			a_pendingTime += a_delta;
		}
		if (closest && a_focused && closest->ref == a_focused->ref) {
			a_focused = std::move(*closest);
			a_pendingTime = 0.0F;
			return false;
		}
		if (closest && a_pendingTime >= a_delay) {
			a_focused = std::move(*closest);
			return true;
		}

		// Slots can change every frame while another marker is acquiring focus.
		// Keep the old focus only if its reference still has a current slot.
		if (current) {
			a_focused = std::move(*current);
			return false;
		}
		const bool cleared = a_focused.has_value();
		a_focused.reset();
		return cleared;
	}
}
