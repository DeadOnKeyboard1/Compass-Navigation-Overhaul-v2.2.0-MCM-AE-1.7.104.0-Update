# Compass Navigation Overhaul 2.3.9

Unofficial update of [Compass Navigation Overhaul](https://github.com/alexsylex/CompassNavigationOverhaul) by alexsylex, maintained by DeadOnKeyboard.

![Platform Windows](https://img.shields.io/badge/platform-Windows-555555?style=flat-square)
![Skyrim 1.7.104.0](https://img.shields.io/badge/Skyrim-1.7.104.0-007ec6?style=flat-square)
![Edition AE](https://img.shields.io/badge/edition-AE-005b96?style=flat-square)
![SKSE 2.3.1](https://img.shields.io/badge/SKSE-2.3.1-e57640?style=flat-square)
[![License GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-97ca00?style=flat-square)](LICENSE)

## Install

1. Install the [original Compass Navigation Overhaul 2.2.0](https://www.nexusmods.com/skyrimspecialedition/mods/74484) for its HUD assets and a compatible [Infinity UI](https://www.nexusmods.com/skyrimspecialedition/mods/74483).
2. Use [SKSE 2.3.1](https://skse.silverlock.org/) and the [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) for Skyrim **1.7.104.0**.
3. Install this update so its DLL wins conflicts with the original. Remove any older CNO update that supplied the MCM registration ESP.
4. Open **Compass Navigation Overhaul** in [SKSE Menu Framework](https://www.nexusmods.com/skyrimspecialedition/mods/120352) to change settings live.

SKSE Menu Framework provides the in-game controls. The INI remains available for manual configuration. **Save** commits settings to `Data/SKSE/Plugins/CompassNavigationOverhaul.user.ini` and **Reload** reads the latest settings from disk. The framework menu follows Skyrim's language setting, with English fallback. The update includes English, German, French, Italian, Spanish, Polish, Russian, Japanese, Traditional Chinese and Czech.

The x64 DLL requires runtime **1.7.104.0**. Its native marker hooks are qualified against that executable and the matching Address Library format 5.

## Source

See [BUILD.md](BUILD.md) for the exact dependencies and build commands. [CHANGELOG.md](CHANGELOG.md) covers the update history. The primary license is [GPL-3.0-or-later](LICENSE). See [NOTICE.md](NOTICE.md) for attribution.
