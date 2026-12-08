#include "utils/MarkerFocus.h"

#include <array>
#include <iostream>

namespace
{
	struct Marker
	{
		const int* ref;
		float angleToPlayerCamera;
		unsigned index;
	};
}

int main()
{
	const int first = 1;
	const int second = 2;
	const int* pending = nullptr;
	float elapsed = 0.0F;
	std::optional<Marker> focused{ Marker{ &first, 4.0F, 5 } };
	auto update = [&](std::span<Marker> markers) {
		return util::UpdateMarkerFocus(markers, focused, pending, elapsed, 0.06F, 0.10F);
	};

	std::array moved{ Marker{ &second, 2.0F, 5 }, Marker{ &first, 4.0F, 7 } };
	if (update(moved) || !focused || focused->ref != &first || focused->index != 7) {
		std::cerr << "Focus retained a stale slot while the next marker was acquiring focus\n";
		return 1;
	}

	std::array replacement{ Marker{ &second, 2.0F, 7 } };
	if (!update(replacement) || focused || pending != &second) {
		std::cerr << "Removed marker stayed focused, or the pending focus delay was lost\n";
		return 1;
	}
	if (!update(replacement) || !focused || focused->ref != &second || focused->index != 7) {
		std::cerr << "New marker did not acquire focus after the configured delay\n";
		return 1;
	}
	if (!update({}) || focused || update({})) {
		std::cerr << "Empty frame must clear focus exactly once\n";
		return 1;
	}

	if (!util::UpdateMarkerFocus(std::span<Marker>(moved), focused, pending, elapsed, 0.06F, 0.0F) ||
		!focused || focused->ref != &second) {
		std::cerr << "A zero focus delay must select a marker on the first frame\n";
		return 1;
	}

	std::array invalid{ Marker{ &second, std::numeric_limits<float>::quiet_NaN(), 5 },
		Marker{ nullptr, 0.0F, 7 } };
	if (!update(invalid) || focused || pending) {
		std::cerr << "A marker with an invalid angle or reference must not retain focus\n";
		return 1;
	}
	const auto tick = [&](float delta) {
		return util::UpdateMarkerFocus(std::span<Marker>(replacement), focused, pending, elapsed, delta, 0.125F);
	};
	if (tick(0.5F) || tick(std::numeric_limits<float>::quiet_NaN()) || tick(-0.1F) || elapsed != 0.0F ||
		!tick(0.125F) || !focused || focused->ref != &second) {
		std::cerr << "The focus timer must ignore invalid deltas and fire at the exact threshold\n";
		return 1;
	}
	std::cout << "Native marker focus tests: PASS\n";
}
