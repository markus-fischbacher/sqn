# SPDX-License-Identifier: AGPL-3.0-only
"""The Mac installer's sources: what gets deleted, what the CI test may run, texts in both languages, the Intel check.
Nothing is built, installed or deleted here (the real run is tools/installer_test_mac.sh, on a CI runner only)."""
import json
import os
import re
import shutil
import subprocess
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "packaging/mac/installer"
DIST = ET.parse(SRC / "distribution.xml").getroot()
UNINSTALL = (SRC / "uninstall.command").read_text(encoding="utf-8")

SYSTEM = {
    "/Library/Audio/Plug-Ins/VST3/Sine Qua Non.vst3",
    "/Library/Audio/Plug-Ins/Components/Sine Qua Non.component",
    "/Applications/Sine Qua Non.app",
    "/Library/Application Support/Klirrwerk/SQN",
}
USER = {"$HOME/Library/Klirrwerk/SQN", "$HOME/Music/Sine Qua Non"}


def strings(language):
    text = (SRC / f"resources/{language}.lproj/Localizable.strings").read_text(encoding="utf-8")
    return dict(re.findall(r'^"(\w+)" = "(.*)";$', text, re.M))


class UninstallTest(unittest.TestCase):
    def test_every_delete_is_a_fixed_path(self):
        lines = [line.strip() for line in UNINSTALL.splitlines() if re.search(r"\brm\b", line.split("#")[0])]
        targets = []
        for line in lines:
            match = re.fullmatch(r'(sudo )?rm -rf "([^"*?\[]+)"', line)
            self.assertTrue(match, f"not a plain delete of one quoted path: {line}")
            sudo, target = match.groups()
            self.assertEqual(bool(sudo), target in SYSTEM, line)
            targets.append(target)
        self.assertEqual(set(targets), SYSTEM | USER)

    def test_home_is_checked_and_user_data_is_asked_for(self):
        self.assertIn('[[ "${HOME:-}" != /?* ]]', UNINSTALL)
        self.assertIn("set -euo pipefail", UNINSTALL)
        for target in USER:
            before = UNINSTALL[:UNINSTALL.index(f'rm -rf "{target}"')]
            question = before[before.rindex("if [["):]
            self.assertIn("&& confirmed", question, target)
            self.assertNotIn("fi\n", question, target)

    def test_forgets_the_receipts_of_all_parts(self):
        ids = {ref.get("id") for ref in DIST.iter("pkg-ref")}
        self.assertEqual(set(re.findall(r"com\.klirrwerk\.sqn\.pkg\.\w+", UNINSTALL)), ids)


class InstallerTest(unittest.TestCase):
    def test_both_languages_have_every_text(self):
        keys = {DIST.findtext("title")}
        keys |= {choice.get(a) for choice in DIST.iter("choice") for a in ("title", "description") if choice.get(a)}
        keys |= {f"{k}_{a}" for k in re.findall(r"refuse\('(\w+)'\)", DIST.findtext("script")) for a in ("title", "message")}
        for language in ("de", "en"):
            self.assertEqual(set(strings(language)), keys, language)
            for page in ("welcome", "conclusion"):
                self.assertIsNotNone(DIST.find(page))
                self.assertIn("Sine Qua Non", (SRC / f"resources/{language}.lproj/welcome.html").read_text(encoding="utf-8"))
                self.assertTrue((SRC / f"resources/{language}.lproj/{page}.html").is_file())

    def test_licence_is_shown_and_only_for_all_users(self):
        self.assertEqual(DIST.find("license").get("file"), "LICENSE.txt")
        self.assertEqual(DIST.find("domains").attrib,
                         {"enable_anywhere": "false", "enable_currentUserHome": "false", "enable_localSystem": "true"})

    @unittest.skipUnless(shutil.which("node"), "needs node to run the installer's JavaScript")
    def test_intel_and_old_macos_are_refused(self):
        run = DIST.findtext("script") + """
const results = [];
for (const [arm, version] of [[1, '11.0'], [1, '27.3'], [undefined, '15.0'], [1, '10.15']]) {
    globalThis.my = { result: {} };
    globalThis.system = {
        sysctl: () => arm, version: { ProductVersion: version }, localizedString: (k) => k,
        compareVersions: (a, b) => a.localeCompare(b, 'en', { numeric: true }),
    };
    results.push([installationCheck(), my.result.type || '', my.result.title || '']);
}
console.log(JSON.stringify(results));
"""
        out = subprocess.run(["node", "-e", run], capture_output=True, text=True, check=True).stdout
        self.assertEqual(json.loads(out), [[True, "", ""], [True, "", ""], [False, "Fatal", "intel_title"], [False, "Fatal", "old_macos_title"]])


class CiTest(unittest.TestCase):
    @unittest.skipIf(os.name == "nt", "bash script")
    def test_install_test_refuses_outside_ci(self):
        # Without both variables it must stop before it touches anything.
        for extra in ({}, {"CI": "true"}, {"GITHUB_ACTIONS": "true"}):
            env = {k: v for k, v in os.environ.items() if k not in ("CI", "GITHUB_ACTIONS")} | extra
            run = subprocess.run(["bash", str(ROOT / "tools/installer_test_mac.sh"), "/nonexistent"], env=env, capture_output=True, text=True)
            self.assertEqual(run.returncode, 1)
            self.assertIn("only on a GitHub runner", run.stderr)

    def test_same_pluginval_as_the_product_build(self):
        tags = [re.search(r"PLUGINVAL_TAG: '(v[0-9.]+)'", (ROOT / f".github/workflows/{name}.yml").read_text(encoding="utf-8")).group(1)
                for name in ("build", "installer", "release")]
        self.assertEqual(len(set(tags)), 1, tags)


if __name__ == "__main__":
    unittest.main()
