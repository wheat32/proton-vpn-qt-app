"""
tst_fetchCliDebs.py
appimage/fetch-cli-debs.py picks the Proton packages the Standalone AppImage
bundles with its CLI, within the versions the CLI's Depends field accepts.
Debian orders "~" before everything (7.0.0~rc1 < 7.0.0), and since 1.2.0 the
CLI names api-core with both a lower and an upper bound written that way; a
wrong pick builds cleanly and then fails at run time. Run by CTest, offline.
"""

import importlib.util
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parents[2] / "appimage" / "fetch-cli-debs.py"
_spec = importlib.util.spec_from_file_location("fetch_cli_debs", SCRIPT)
fetch = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(fetch)

# proton-vpn-cli's Depends field, as Proton's apt repo lists it.
DEPENDS_1_1_3 = (
    "python3-click, python3-dbus-fast, python3-proton-core, python3-proton-keyring-linux (>= 0.2.2), "
    "python3-proton-vpn-api-core (>= 6.0.0), python3-tabulate, python3:any (>= 3.2~), "
    "python3-proton-vpn-api-core (<< 7.0.0~), python3-packaging, proton-vpn-daemon"
)
DEPENDS_1_2_0 = (
    "python3-click, python3-dbus-fast, python3-proton-core, python3-proton-keyring-linux (>= 0.2.2), "
    "python3-proton-vpn-api-core (>= 7.0.0~), python3-tabulate, python3:any (>= 3.2~), "
    "python3-proton-vpn-api-core (<< 8.0.0~), python3-packaging, proton-vpn-daemon"
)

API_CORE = "python3-proton-vpn-api-core"
# api-core as the repo might list it, in no order.
API_CORE_ENTRIES = [{"Version": v} for v in ("7.0.0", "6.3.0", "8.0.0~rc1", "5.2.5", "8.0.0", "6.1.2")]


class TstFetchCliDebs(unittest.TestCase):
    def test_debianCompare_ordersAsDpkg(self):
        ascending = ["5.2.5", "6.3.0", "7.0.0~", "7.0.0~rc1", "7.0.0", "7.0.1", "7.10.0", "8.0.0~", "8.0.0", "1:0.1"]
        for lower, higher in zip(ascending, ascending[1:]):
            with self.subTest(lower=lower, higher=higher):
                self.assertLess(fetch.debian_compare(lower, higher), 0)
                self.assertGreater(fetch.debian_compare(higher, lower), 0)

    def test_debianCompare_equalVersions(self):
        self.assertEqual(fetch.debian_compare("7.0.0", "7.0.0"), 0)
        self.assertEqual(fetch.debian_compare("0.14.04", "0.14.4"), 0)

    def test_debianCompare_revision(self):
        self.assertLess(fetch.debian_compare("1.0-1", "1.0-2"), 0)
        self.assertLess(fetch.debian_compare("1.0", "1.0-1"), 0)

    def test_versionBounds_samePackageTwice_keepsBoth(self):
        bounds = fetch.version_bounds(DEPENDS_1_2_0)
        self.assertEqual(bounds[API_CORE], [(">=", "7.0.0~"), ("<<", "8.0.0~")])
        self.assertEqual(bounds["python3-proton-keyring-linux"], [(">=", "0.2.2")])
        self.assertEqual(bounds["python3-tabulate"], [])
        self.assertEqual(bounds["python3:any"], [(">=", "3.2~")])

    def test_latestSatisfying_cli120_takesApiCore7(self):
        bounds = fetch.version_bounds(DEPENDS_1_2_0)[API_CORE]
        self.assertEqual(fetch.latest_satisfying(API_CORE, API_CORE_ENTRIES, bounds)["Version"], "7.0.0")

    def test_latestSatisfying_cli113_staysOnApiCore6(self):
        bounds = fetch.version_bounds(DEPENDS_1_1_3)[API_CORE]
        self.assertEqual(fetch.latest_satisfying(API_CORE, API_CORE_ENTRIES, bounds)["Version"], "6.3.0")

    def test_latestSatisfying_noBounds_takesNewest(self):
        self.assertEqual(fetch.latest_satisfying(API_CORE, API_CORE_ENTRIES, [])["Version"], "8.0.0")

    def test_latestSatisfying_nothingFits_failsBuild(self):
        with self.assertRaises(SystemExit):
            fetch.latest_satisfying(API_CORE, API_CORE_ENTRIES, [(">=", "9.0.0~")])


if __name__ == "__main__":
    unittest.main()
