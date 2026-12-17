"""Release brand guard for the plugin host, packages and runtime paths."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

class BrandIdentityTests(unittest.TestCase):
    def test_public_plugin_and_distinct_ids(self):
        cmake = (ROOT / 'CMakeLists.txt').read_text()
        self.assertIn('PRODUCT_NAME BeatSling', cmake)
        self.assertIn('BUNDLE_ID audio.beatsling.plugin', cmake)
        self.assertIn('PLUGIN_MANUFACTURER_CODE Bslg PLUGIN_CODE Bsl1', cmake)
        self.assertIn('return "BeatSling";', (ROOT / 'Source/PluginProcessor.h').read_text())

    def test_bundle_and_uninstall_target_the_new_product(self):
        script = ROOT / 'packaging/windows/BeatSling.nsi'
        self.assertTrue(script.is_file(), 'The installer retains its prior product filename')
        nsis = script.read_text()
        self.assertIn('Uninstall\\BeatSling.VST3.x64', nsis)
        self.assertIn('BeatSling.vst3', nsis)
        self.assertIn('Application Support/BeatSling', (ROOT / 'packaging/macos/mac-common.sh').read_text())
        self.assertIn('/BeatSling.vst3', (ROOT / 'packaging/macos/mac-common.sh').read_text())
        self.assertIn('BeatSling/download-folder.txt', (ROOT / 'Source/DownloadLocation.h').read_text())

if __name__ == '__main__':
    unittest.main()
