import importlib.util
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "brabexia/tools/create_account.py"
SPEC = importlib.util.spec_from_file_location("create_account", SCRIPT)
create_account = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(create_account)


class CreateAccountTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.data = self.root / "data"
        (self.data / "accounts").mkdir(parents=True)
        (self.data / "players").mkdir()
        (self.data / "accounts/100000.xml").write_text("<account/>")
        (self.data / "accounts/100001.xml").write_text("<account/>")
        (self.root / "config.lua").write_text("guestaccount = 100002\n")

    def tearDown(self):
        self.temp.cleanup()

    def test_creates_account_and_character_with_matching_ids(self):
        account_id = create_account.create_account(
            self.data,
            self.root / "config.lua",
            "New Knight",
            "verysecret",
            sex=1,
            vocation=1,
        )

        self.assertEqual(account_id, 100003)
        account = create_account.ET.parse(
            self.data / f"accounts/{account_id}.xml"
        ).getroot()
        player = create_account.ET.parse(
            self.data / "players/New Knight.xml"
        ).getroot()
        self.assertEqual(account.get("pass"), "verysecret")
        self.assertEqual(account.find("characters/character").get("name"), "New Knight")
        self.assertEqual(player.get("account"), str(account_id))
        self.assertEqual(player.find("spawn").attrib, {"x": "169", "y": "235", "z": "7"})

    def test_rejects_duplicate_name_without_writing_files(self):
        (self.data / "players/Knight One.xml").write_text("<player/>")
        with self.assertRaisesRegex(ValueError, "already in use"):
            create_account.create_account(
                self.data,
                self.root / "config.lua",
                "knight one",
                "verysecret",
                sex=1,
                vocation=1,
            )
        self.assertEqual(len(list((self.data / "accounts").glob("*.xml"))), 2)

    def test_rejects_path_traversal_and_invalid_vocation(self):
        for name, vocation in (("../outside", 1), ("Valid Name", 4)):
            with self.subTest(name=name, vocation=vocation):
                with self.assertRaises(ValueError):
                    create_account.create_account(
                        self.data,
                        self.root / "config.lua",
                        name,
                        "verysecret",
                        sex=1,
                        vocation=vocation,
                    )


if __name__ == "__main__":
    unittest.main()
