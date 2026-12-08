#pragma once

namespace settings
{
    struct Snapshot
    {
#define CNO_FLOAT(ns, name, section, key, title, minimum, maximum, fallback) float ns##_##name = fallback;
#define CNO_BOOL(ns, name, section, key, title, fallback) bool ns##_##name = fallback;
#include "SettingsEntries.def"
#undef CNO_FLOAT
#undef CNO_BOOL
        int logLevel = 4;
        bool operator==(const Snapshot&) const = default;
    };

    Snapshot CaptureSnapshot();  // Game thread only.
    void SetPreview(const Snapshot& a_settings);  // Game thread only.
    void ClearPreview();  // Follow with Reload to restore file settings.
    bool SaveSnapshot(const Snapshot& a_settings);  // Game thread only; atomic file replacement.
}
