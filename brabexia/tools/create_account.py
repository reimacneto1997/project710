#!/usr/bin/env python3
import getpass
import os
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
FIRST_ACCOUNT_ID = 100000
MAX_ACCOUNT_ID = 2147483647
VOCATIONS = {"1": "Knight", "2": "Paladin", "3": "Mage"}
CHARACTER_NAME = re.compile(r"[A-Za-z][A-Za-z0-9]*(?: [A-Za-z0-9]+)*\Z")


def guest_account_id(config_path):
    match = re.search(
        r"^\s*guestaccount\s*=\s*(\d+)",
        config_path.read_text(encoding="utf-8"),
        re.MULTILINE,
    )
    return int(match.group(1)) if match else 111111


def next_account_id(accounts_dir, guest_id):
    used = {
        int(path.stem)
        for path in accounts_dir.glob("*.xml")
        if path.stem.isdigit()
    }
    candidate = FIRST_ACCOUNT_ID
    while candidate <= MAX_ACCOUNT_ID:
        if candidate != guest_id and candidate not in used:
            return candidate
        candidate += 1
    raise RuntimeError("No account numbers remain in the supported range.")


def build_player(name, account_id, sex, vocation):
    health, mana, capacity = {
        1: (150, 0, 400),
        2: (150, 0, 300),
        3: (100, 35, 300),
    }[vocation]
    look_type = (128 if sex == 1 else 136) + vocation - 1

    player = ET.Element(
        "player",
        {
            "name": name,
            "account": str(account_id),
            "sex": str(sex),
            "lookdir": "0",
            "exp": "0",
            "voc": str(vocation),
            "level": "1",
            "maglevel": "0",
            "access": "0",
            "cap": str(capacity),
        },
    )
    ET.SubElement(
        player,
        "mana",
        {"now": str(mana), "max": str(mana), "spent": "0"},
    )
    ET.SubElement(
        player,
        "health",
        {"now": str(health), "max": str(health), "food": "0"},
    )
    ET.SubElement(
        player,
        "look",
        {
            "type": str(look_type),
            "head": "0",
            "body": "0",
            "legs": "0",
            "feet": "0",
        },
    )
    ET.SubElement(player, "spawn", {"x": "169", "y": "235", "z": "7"})
    ET.SubElement(player, "temple", {"x": "169", "y": "235", "z": "7"})
    skills = ET.SubElement(player, "skills")
    for skill_id in range(7):
        ET.SubElement(
            skills,
            "skill",
            {"skillid": str(skill_id), "level": "10", "tries": "0"},
        )
    ET.SubElement(player, "inventory")
    return player


def write_new_file(path, content):
    descriptor = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    try:
        with os.fdopen(descriptor, "wb") as output:
            output.write(content)
            output.flush()
            os.fsync(output.fileno())
    except Exception:
        path.unlink(missing_ok=True)
        raise


def create_account(data_dir, config_path, name, password, sex, vocation):
    if not CHARACTER_NAME.fullmatch(name) or not 3 <= len(name) <= 25:
        raise ValueError(
            "Character names must be 3-25 ASCII letters/digits with single spaces."
        )
    if not password.isascii() or not 8 <= len(password) <= 32:
        raise ValueError("Passwords must be 8-32 ASCII characters.")
    if sex not in (0, 1):
        raise ValueError("Sex must be 0 (female) or 1 (male).")
    if vocation not in (1, 2, 3):
        raise ValueError("Vocation must be 1 (Knight), 2 (Paladin), or 3 (Mage).")

    accounts_dir = data_dir / "accounts"
    players_dir = data_dir / "players"
    if not accounts_dir.is_dir() or not players_dir.is_dir():
        raise RuntimeError("Expected accounts/ and players/ directories in data-dir.")
    if any(path.stem.casefold() == name.casefold() for path in players_dir.glob("*.xml")):
        raise ValueError("That character name is already in use.")

    account_id = next_account_id(accounts_dir, guest_account_id(config_path))
    account = ET.Element(
        "account", {"pass": password, "type": "1", "premDays": "0"}
    )
    characters = ET.SubElement(account, "characters")
    ET.SubElement(characters, "character", {"name": name})

    player_xml = ET.tostring(
        build_player(name, account_id, sex, vocation),
        encoding="utf-8",
        xml_declaration=True,
    )
    account_xml = ET.tostring(
        account, encoding="utf-8", xml_declaration=True
    )
    player_path = players_dir / (name + ".xml")
    account_path = accounts_dir / (str(account_id) + ".xml")

    write_new_file(player_path, player_xml)
    try:
        write_new_file(account_path, account_xml)
    except Exception:
        player_path.unlink(missing_ok=True)
        raise
    return account_id


def main():
    print("Local Brabexia account creator (not an internet-facing web service).")
    print("Passwords are stored as plain text because this server requires that.")
    name = input("Character name (3-25 letters/digits/spaces): ").strip()
    password = getpass.getpass("Password (8-32 ASCII characters): ")
    if password != getpass.getpass("Confirm password: "):
        raise ValueError("Passwords do not match.")

    print("Vocations: 1) Knight  2) Paladin  3) Mage")
    vocation = int(input("Choose vocation [1-3]: "))
    sex = int(input("Sex [0=female, 1=male]: "))
    account_id = create_account(DATA, ROOT / "config.lua", name, password, sex, vocation)
    print(f"Account created. Account number: {account_id}; character: {name}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError) as error:
        print(f"Could not create account: {error}", file=sys.stderr)
        raise SystemExit(1)
