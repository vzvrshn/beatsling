"""Public one-file installer contract; generic packager remains usable offline."""
import importlib.util
import pathlib
import tempfile
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[1]
WIN=ROOT/'packaging/windows'
spec=importlib.util.spec_from_file_location('setup_builder',WIN/'build_setup.py')
builder=importlib.util.module_from_spec(spec)
spec.loader.exec_module(builder)

class OnlineSetup(unittest.TestCase):
    def test_exact_published_asset_is_pinned(self):
        manifest={'files':[{'file':'yt-dlp.exe','source':'https://github.com/yt-dlp/yt-dlp/releases/download/2026.12.06/yt-dlp.exe','sha256':'ac8abef21e2c2a6a341cff7969b05497aad40390b22beb5ab1bd1cdcf8792df5'}]}
        builder.validate_online_manifest(manifest)
        fetcher=(WIN/'fetch_yt_dlp.cpp').read_text(encoding='utf-8')
        self.assertIn('WINHTTP_OPTION_REDIRECT_POLICY_NEVER',fetcher)
        self.assertIn('BCryptHashData',fetcher)
        self.assertIn(manifest['files'][0]['sha256'],fetcher)
        self.assertIn(manifest['files'][0]['source'],fetcher)
        self.assertLess(fetcher.index('const auto bytes = DownloadPinned()'), fetcher.index('WriteVerified(bytes)'))
        manifest['files'][0]['source']='https://example.test/yt-dlp.exe'
        with self.assertRaises(ValueError):builder.validate_online_manifest(manifest)

    def test_consent_and_fetch_precede_checkout_writes(self):
        code=(WIN/'BeatSling.nsi').read_text(encoding='utf-8-sig')
        step=code.split('Section "BeatSling VST3"',1)[1]
        self.assertLess(step.index('Call DownloadUpstreamHelper'), step.index('!include "${INSTALL_FILES}"'))
        self.assertLess(step.index('Call DownloadUpstreamHelper'), step.index('WriteUninstaller'))
        inc=(WIN/'OnlineHelper.nsh').read_text()
        self.assertIn('/DOWNLOADYTDLP=',inc)
        self.assertIn('MB_DEFBUTTON2',inc)
        self.assertIn('StrCmpS $R8 "YES"',inc)
        self.assertNotIn('ExecutionPolicy',inc)

    def test_dynamic_helper_is_removed_but_never_embedded(self):
        with tempfile.TemporaryDirectory() as d:
            root=pathlib.Path(d)
            tools=root/'BeatSling.vst3/Contents/Resources/tools'
            tools.mkdir(parents=True)
            helper=tools/'yt-dlp.exe'
            helper.touch()
            with self.assertRaises(ValueError):builder.nsis_files(root, online=True)
            helper.unlink()
            entries,install,remove=builder.nsis_files(root,online=True)
            self.assertFalse(any('yt-dlp.exe' in s for s in install))
            self.assertTrue(any('yt-dlp.exe' in s for s in remove))

if __name__=='__main__':unittest.main()
