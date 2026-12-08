import configparser
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class MenuSchemaTests(unittest.TestCase):
    def test_every_shipped_setting_has_a_menu_binding(self):
        config = configparser.ConfigParser(interpolation=None)
        config.optionxform = str
        with (ROOT / "config/CompassNavigationOverhaul.ini").open(encoding="utf-8-sig") as file:
            config.read_file(file)
        packaged = {(section, key) for section in config.sections() for key in config[section]}
        definitions = (ROOT / "include/SettingsEntries.def").read_text()
        bindings = re.findall(r'CNO_(?:FLOAT|BOOL)\([^,]+,[^,]+,\s*"([^"]+)",\s*"([^"]+)"', definitions)
        bindings.append(("Debug", "uLogLevel"))
        self.assertEqual(packaged, set(bindings))
        self.assertEqual(len(bindings), len(packaged))

    def test_every_label_has_all_existing_translations(self):
        definitions = (ROOT / "include/SettingsEntries.def").read_text()
        keys = set(re.findall(r'"(\$CNO_[^"]+_Title)"', definitions))
        keys |= {key[:-6] + "_Desc" for key in keys}
        keys |= {"$CNO_Page_QuestList", "$CNO_Page_Compass"}
        menu = (ROOT / "source/SettingsMenu.cpp").read_text(encoding="utf-8")
        keys |= set(re.findall(r'"(\$CNO_SMF_[^"]+)"', menu))
        paths = sorted((ROOT / "Interface/Translations").glob("CompassNavigationOverhaul_*.txt"))
        languages = {path.stem.rsplit("_", 1)[1] for path in paths}
        self.assertEqual(languages, {"ENGLISH", "GERMAN", "FRENCH", "ITALIAN", "SPANISH",
                                    "POLISH", "RUSSIAN", "JAPANESE", "CHINESE", "CZECH"})
        for path in paths:
            entries = [line.split("\t", 1) for line in path.read_text(encoding="utf-16").splitlines()]
            labels = {key for key, value in entries if value.strip()}
            with self.subTest(language=path.stem):
                self.assertFalse(keys - labels)
