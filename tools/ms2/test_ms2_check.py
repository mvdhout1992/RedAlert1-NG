"""Regression suite for tools/ms2/ms2_check.py and catalogue.json (stdlib unittest)."""
import ast
import copy
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SCRIPT = HERE / "ms2_check.py"
CATALOGUE = HERE / "catalogue.json"
sys.path.insert(0, str(HERE))
import ms2_check  # noqa: E402

EXPECTED_CONDITIONS = {
    "RegionEntered": ("P0", "Edge"), "RegionOccupied": ("P0", "Level"),
    "RegionClear": ("P0", "Level"), "ObjectDestroyed": ("P0", "Edge"),
    "ObjectCaptured": ("P0", "Edge"), "ObjectOwnedBy": ("P0", "Level"),
    "ObjectCount": ("P0", "Level"), "CreditsAtLeast": ("P0", "Level"),
    "VariableCompare": ("P0", "Level"), "TimerExpired": ("P0", "Edge"),
    "ObjectiveState": ("P0", "Level"), "TeamCount": ("P0", "Level"),
    "AllDestroyed": ("P0", "Level"), "RuleFired": ("P0", "Level"),
    "PowerBelow": ("P1", "Level"), "ObjectHealthBelow": ("P1", "Edge"),
    "SpyInfiltrated": ("P1", "Edge"), "Thieved": ("P1", "Edge"),
    "SuperweaponFired": ("P1", "Edge"), "CratePickedUp": ("P1", "Edge"),
    "TeamLeftMap": ("P1", "Edge"), "AllBridgesDestroyed": ("P1", "Level"),
    "TagExists": ("P1", "Level"), "Allied": ("P2", "Level"),
    "AtWar": ("P2", "Level"), "RandomChance": ("P2", "Edge"),
}
EXPECTED_ACTIONS = {
    "SetVariable": "P0", "AddVariable": "P0", "SetObjective": "P0",
    "StartTimer": "P0", "StopTimer": "P0", "SetTimer": "P0", "AddTimer": "P0",
    "Message": "P0", "PlaySound": "P0", "PlaySpeech": "P0", "PlayMusic": "P0",
    "Win": "P0", "Lose": "P0", "CreateTeam": "P0", "ReinforceTeam": "P0",
    "DestroyTeam": "P0", "EnableRule": "P0", "DisableRule": "P0",
    "RearmRule": "P0", "RevealRegion": "P0", "RevealMap": "P0",
    "GiveCredits": "P0", "DestroyObject": "P0", "SetTeamOrders": "P1",
    "ChangeOwner": "P1", "Ally": "P1", "DeclareWar": "P1",
    "GrantSuperweapon": "P1", "FireSuperweapon": "P1", "DropZoneFlare": "P1",
    "PlayMovie": "P1", "GrowShroud": "P2", "EvacuateCivilians": "P2",
}
EXPECTED_ORDERS = {
    "Move": "P0", "Attack": "P0", "Guard": "P0", "Patrol": "P0", "Wait": "P0",
    "Stop": "P0", "Hunt": "P0", "Deploy": "P0", "Unload": "P0", "Load": "P0",
    "Retreat": "P0", "Goto": "P0", "Capture": "P1", "Spy": "P1", "Escort": "P1",
    "Harvest": "P1", "Repair": "P1", "Follow": "P1",
}
EXPECTED_CAPS = {
    "rules": 256, "conditionsPerRule": 32, "actionsPerRule": 32, "regions": 64,
    "cellsPerRegion": 256, "tags": 64, "variables": 32, "timers": 32,
    "objectives": 64, "teamTypes": 64, "messages": 64, "orderSets": 64,
    "stepsPerOrderSet": 64, "memberEntriesPerTeam": 16, "actionsPerOrderStep": 4,
}
EXPECTED_ENUMS = {
    "houseFilter": ["Players", "Allies", "Enemies", "Any"],
    "objectClass": ["Any", "Infantry", "Unit", "Aircraft", "Building", "Vessel"],
    "objectiveState": ["Hidden", "Active", "Complete", "Failed"],
    "variableOp": ["eq", "ne", "lt", "le", "gt", "ge"],
    "teamFlags": ["Recruitable", "Prebuilt", "Autocreate", "Suicide", "RoundAbout"],
    "destroyTeamMode": ["Disband", "Kill"],
    "grantSuperweaponMode": ["Once", "Recharge"],
    "fireSuperweaponTarget": ["Region", "Tag", "Cell"],
    "quarry": ["Anything", "Buildings", "Harvesters", "Infantry", "Vehicles",
               "Factories", "Defense", "Threat", "Power", "Fakes"],
    "formation": ["None", "Tight", "Loose", "WedgeN", "WedgeE", "WedgeS",
                  "WedgeW", "LineNS", "LineEW"],
    "destroyCategory": ["Buildings", "Units", "Aircraft", "Vessels", "All"],
    "teamBodyField": ["Owner", "Origin", "Members", "Max", "Priority", "Flags", "Orders"],
}


def run_cli(*args):
    env = dict(os.environ, PYTHONIOENCODING="utf-8")
    return subprocess.run([sys.executable, str(SCRIPT)] + list(args),
                          capture_output=True, text=True, encoding="utf-8", env=env)


def run_bytes(*args):
    return subprocess.run([sys.executable, str(SCRIPT)] + list(args),
                          capture_output=True)


def check(kind, name, *fields):
    args = ["check", "--kind", kind, "--name", name]
    for field in fields:
        args += ["--field", field]
    return run_cli(*args)


class ExportTests(unittest.TestCase):
    def test_review_check_1_export_is_deterministic_valid_json(self):
        a = run_bytes("export")
        b = run_bytes("export")
        self.assertEqual(a.returncode, 0, a.stderr)
        self.assertEqual(a.stdout, b.stdout)
        self.assertTrue(a.stdout.endswith(b"\n"))
        self.assertNotIn(b"\r", a.stdout)
        text = a.stdout.decode("utf-8")
        data = json.loads(text)
        self.assertEqual(ms2_check.canonical_json(data), text)
        tool = subprocess.run([sys.executable, "-m", "json.tool"], input=a.stdout,
                              capture_output=True)
        self.assertEqual(tool.returncode, 0, tool.stderr)
        self.assertEqual(json.loads(tool.stdout.decode("utf-8")), data)

    def test_export_matches_catalogue_file_and_is_valid(self):
        data = json.loads(CATALOGUE.read_text(encoding="utf-8"))
        self.assertEqual(run_bytes("export").stdout.decode("utf-8"),
                         ms2_check.canonical_json(data))
        self.assertEqual(ms2_check.validate_catalogue(data), [])

    def test_export_rejects_duplicate_json_keys(self):
        with self.assertRaises(ms2_check.CatalogueError):
            ms2_check._no_duplicate_keys([("a", 1), ("a", 2)])


class CoverageTests(unittest.TestCase):
    def setUp(self):
        self.cat = ms2_check.load_catalogue()

    def test_exact_condition_names_priorities_kinds(self):
        conds = self.cat["conditions"]
        self.assertEqual(len(conds), 26)
        self.assertEqual({n: (e["priority"], e["kind"]) for n, e in conds.items()},
                         EXPECTED_CONDITIONS)
        for prio, count in (("P0", 14), ("P1", 9), ("P2", 3)):
            self.assertEqual(sum(1 for p, _ in EXPECTED_CONDITIONS.values() if p == prio), count)

    def test_exact_action_names_priorities(self):
        acts = self.cat["actions"]
        self.assertEqual(len(acts), 33)
        self.assertEqual({n: e["priority"] for n, e in acts.items()}, EXPECTED_ACTIONS)
        for prio, count in (("P0", 23), ("P1", 8), ("P2", 2)):
            self.assertEqual(sum(1 for p in EXPECTED_ACTIONS.values() if p == prio), count)

    def test_exact_order_names_priorities(self):
        orders = self.cat["orders"]
        self.assertEqual(len(orders), 18)
        self.assertEqual({n: e["priority"] for n, e in orders.items()}, EXPECTED_ORDERS)
        for prio, count in (("P0", 12), ("P1", 6)):
            self.assertEqual(sum(1 for p in EXPECTED_ORDERS.values() if p == prio), count)

    def test_exact_caps(self):
        self.assertEqual(self.cat["caps"], EXPECTED_CAPS)

    def test_shared_enums(self):
        for name, values in EXPECTED_ENUMS.items():
            self.assertIn(name, self.cat["enums"])
            self.assertEqual(self.cat["enums"][name], values)

    def test_every_entry_has_description_and_typed_fields(self):
        enums = self.cat["enums"]
        refs = set(ms2_check.REFERENCE_KINDS)
        for coll in ("conditions", "actions", "orders"):
            for name, entry in self.cat[coll].items():
                label = "%s.%s" % (coll, name)
                self.assertIsInstance(entry["description"], str, label)
                self.assertTrue(entry["description"].strip(), label)
                self.assertIsInstance(entry["fields"], list, label)
                seen = set()
                for field in entry["fields"]:
                    self.assertIn(field["type"], ("integer", "enum", "reference", "boolean"), label)
                    self.assertIsInstance(field["required"], bool, label)
                    self.assertNotIn(field["name"], seen, label)
                    seen.add(field["name"])
                    if field["type"] == "enum":
                        self.assertIn(field["enum"], enums, label)
                    if field["type"] == "reference":
                        self.assertIn(field["reference"], refs, label)
                    if "reference" in field:
                        self.assertIn(field["reference"], refs, label)
                    if field["type"] == "integer":
                        if "min" in field and "max" in field:
                            self.assertLessEqual(field["min"], field["max"], label)
                for group in entry.get("oneOf", []):
                    members = [f for f in entry["fields"] if f.get("group") == group]
                    self.assertGreaterEqual(len(members), 2, label)
                    self.assertTrue(all(not f["required"] for f in members), label)

    def test_enum_values_referenced_exist(self):
        for coll in ("conditions", "actions", "orders"):
            for name, entry in self.cat[coll].items():
                for field in entry["fields"]:
                    if field["type"] == "enum":
                        self.assertIn(field["enum"], self.cat["enums"], name)

    def test_required_spot_checks(self):
        conds, acts, orders = self.cat["conditions"], self.cat["actions"], self.cat["orders"]
        self.assertEqual([f["name"] for f in conds["RegionOccupied"]["fields"]],
                         ["Region", "House", "Class", "Min", "Max"])
        self.assertEqual([f["name"] for f in acts["SetTimer"]["fields"]], ["Timer", "Seconds"])
        self.assertEqual([f["name"] for f in orders["Attack"]["fields"]],
                         ["Quarry", "Region", "Tag"])
        self.assertEqual(orders["Move"]["oneOf"], ["location"])
        self.assertEqual(orders["Attack"]["oneOf"], ["target"])
        self.assertEqual(acts["DestroyTeam"]["fields"][1]["enum"], "destroyTeamMode")
        self.assertEqual(acts["GrantSuperweapon"]["fields"][2]["enum"], "grantSuperweaponMode")
        self.assertEqual(acts["FireSuperweapon"]["fields"][2]["enum"], "fireSuperweaponTarget")
        self.assertEqual(conds["AllBridgesDestroyed"]["fields"], [])
        self.assertEqual(acts["EvacuateCivilians"]["fields"], [])

    def test_every_entry_accepts_generic_valid_arguments(self):
        enums = self.cat["enums"]
        for coll, kind in (("conditions", "condition"), ("actions", "action"), ("orders", "order")):
            for name, entry in self.cat[coll].items():
                args, done_groups = [], set()
                for field in entry["fields"]:
                    if field["required"]:
                        args.append((field, True))
                    elif field.get("group") and field["group"] not in done_groups:
                        args.append((field, True))
                        done_groups.add(field["group"])
                raw = []
                for field, _ in args:
                    if field["type"] == "integer":
                        value = field.get("min", 0)
                        if value < 0:
                            value = 0
                        if "max" in field and value > field["max"]:
                            value = field["max"]
                    elif field["type"] == "enum":
                        value = enums[field["enum"]][0]
                    elif field["type"] == "boolean":
                        value = "true"
                    else:
                        value = "Ref"
                    raw.append("%s=%s" % (field["name"], value))
                result = check(kind, name, *raw)
                self.assertEqual(result.returncode, 0, "%s.%s %r -> %s" % (kind, name, raw, result.stdout))
                self.assertEqual(result.stdout, "ok\n")


class CheckCliTests(unittest.TestCase):
    def test_review_region_occupied_ok(self):
        r = check("condition", "RegionOccupied", "Region=Beach", "House=Players", "Min=1")
        self.assertEqual((r.returncode, r.stdout), (0, "ok\n"))

    def test_review_unknown_field(self):
        r = check("condition", "RegionOccupied", "Region=Beach", "House=Players", "Bogus=1")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout, "Condition.RegionOccupied/Bogus: unknown field\n")

    def test_review_missing_required(self):
        r = check("condition", "RegionOccupied", "Region=Beach")
        self.assertEqual(r.returncode, 1)
        self.assertIn("Condition.RegionOccupied/House: missing required field", r.stdout)

    def test_review_integer_error(self):
        r = check("action", "SetTimer", "Timer=t", "Seconds=abc")
        self.assertEqual(r.returncode, 1)
        self.assertIn("Action.SetTimer/Seconds:", r.stdout)
        self.assertIn("integer", r.stdout)

    def test_review_mutually_exclusive(self):
        r = check("order", "Attack", "Region=Beach", "Tag=Target")
        self.assertEqual(r.returncode, 1)
        self.assertIn("Order.Attack/", r.stdout)
        self.assertIn("mutually exclusive", r.stdout)
        self.assertEqual(len(r.stdout.splitlines()), 1)

    def test_review_move_ok_and_bad_formation(self):
        r = check("order", "Move", "Waypoint=98", "Formation=WedgeN")
        self.assertEqual((r.returncode, r.stdout), (0, "ok\n"))
        r = check("order", "Move", "Waypoint=98", "Formation=WedgeX")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout.splitlines(), [
            "Order.Move/Formation: invalid formation value 'WedgeX' (expected one of: "
            "None, Tight, Loose, WedgeN, WedgeE, WedgeS, WedgeW, LineNS, LineEW)"])

    def test_unknown_operation_name(self):
        r = check("condition", "NoSuchThing", "Region=Beach")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout, "Condition.NoSuchThing: unknown condition name\n")
        r = check("action", "PlaySound")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout, "Action.PlaySound/Sound: missing required field\n")

    def test_bounds(self):
        cases = [
            ("order", "Move", ["Waypoint=100"], "Order.Move/Waypoint", "above maximum"),
            ("order", "Move", ["Waypoint=-1"], "Order.Move/Waypoint", "below minimum"),
            ("condition", "RegionOccupied", ["Region=R", "House=Players", "Min=-1"],
             "Condition.RegionOccupied/Min", "below minimum"),
            ("condition", "PowerBelow", ["House=Spain", "Percent=101"],
             "Condition.PowerBelow/Percent", "above maximum"),
            ("condition", "RandomChance", ["Percent=0", "Stream=s"],
             "Condition.RandomChance/Percent", "below minimum"),
            ("order", "Goto", ["Step=0"], "Order.Goto/Step", "below minimum"),
            ("order", "Goto", ["Step=65"], "Order.Goto/Step", "above maximum"),
            ("action", "AddTimer", ["Timer=t", "Seconds=-1"], None, None),
        ]
        for kind, name, fields, prefix, text in cases:
            r = check(kind, name, *fields)
            if prefix is None:
                self.assertEqual((r.returncode, r.stdout), (0, "ok\n"), fields)
            else:
                self.assertEqual(r.returncode, 1, fields)
                self.assertTrue(r.stdout.startswith(prefix + ":"), r.stdout)
                self.assertIn(text, r.stdout)

    def test_integer_syntax(self):
        for bad in ("1.5", "+1", " 1", "0x10", "", "1e3"):
            r = check("order", "Wait", "Seconds=" + bad)
            self.assertEqual(r.returncode, 1, bad)
            self.assertIn("Order.Wait/Seconds: expected an integer", r.stdout)

    def test_enum_errors(self):
        cases = [
            ("condition", "RegionOccupied", ["Region=R", "House=Players", "Class=Tank"],
             "Condition.RegionOccupied/Class", "objectClass"),
            ("condition", "VariableCompare", ["Variable=v", "Op=xx", "Value=1"],
             "Condition.VariableCompare/Op", "variableOp"),
            ("condition", "ObjectiveState", ["Objective=o", "State=Done"],
             "Condition.ObjectiveState/State", "objectiveState"),
            ("action", "DestroyTeam", ["Team=t", "Mode=Nuke"],
             "Action.DestroyTeam/Mode", "destroyTeamMode"),
            ("action", "GrantSuperweapon", ["House=Players", "Special=IronCurtain", "Mode=Always"],
             "Action.GrantSuperweapon/Mode", "grantSuperweaponMode"),
            ("action", "FireSuperweapon", ["House=Players", "Special=IronCurtain", "Target=Unit"],
             "Action.FireSuperweapon/Target", "fireSuperweaponTarget"),
            ("order", "Attack", ["Quarry=Vessels"], "Order.Attack/Quarry", "quarry"),
            ("condition", "AllDestroyed", ["House=Players", "Category=Tanks"],
             "Condition.AllDestroyed/Category", "destroyCategory"),
        ]
        for kind, name, fields, prefix, enum_name in cases:
            r = check(kind, name, *fields)
            self.assertEqual(r.returncode, 1, fields)
            self.assertTrue(r.stdout.startswith(prefix + ":"), r.stdout)
            self.assertIn(enum_name, r.stdout)

    def test_house_filter_and_concrete_names(self):
        for value in ("Players", "Allies", "Enemies", "Any", "Spain", "House1"):
            r = check("action", "GiveCredits", "House=" + value, "Amount=-50")
            self.assertEqual((r.returncode, r.stdout), (0, "ok\n"), value)
        r = check("action", "GiveCredits", "House=bad name", "Amount=1")
        self.assertEqual(r.returncode, 1)
        self.assertIn("Action.GiveCredits/House:", r.stdout)

    def test_reference_values(self):
        r = check("order", "Follow", "Team=Alpha")
        self.assertEqual((r.returncode, r.stdout), (0, "ok\n"))
        r = check("order", "Follow", "Tag=bad tag")
        self.assertEqual(r.returncode, 1)
        self.assertIn("Order.Follow/Tag: expected a tag name", r.stdout)
        r = check("action", "PlayMovie", "Movie=")
        self.assertEqual(r.returncode, 1)
        self.assertIn("Action.PlayMovie/Movie: expected a movie name", r.stdout)

    def test_one_of_required_and_exclusive(self):
        cases = [
            ("order", "Move", [], "Order.Move/location", "exactly one of Region, Waypoint"),
            ("order", "Attack", [], "Order.Attack/target", "exactly one of Quarry, Region, Tag"),
            ("order", "Follow", [], "Order.Follow/follow", "exactly one of Tag, Team"),
            ("condition", "SpyInfiltrated", [], "Condition.SpyInfiltrated/target",
             "exactly one of BuildingType, Tag"),
            ("action", "DropZoneFlare", [], "Action.DropZoneFlare/location",
             "exactly one of Region, Waypoint"),
        ]
        for kind, name, fields, prefix, text in cases:
            r = check(kind, name, *fields)
            self.assertEqual(r.returncode, 1, name)
            self.assertIn(prefix + ": " + text, r.stdout)
        r = check("order", "Move", "Region=Beach", "Waypoint=5")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout, "Order.Move/Waypoint: mutually exclusive arguments: "
                                   "Waypoint cannot be combined with Region (group location)\n")
        r = check("condition", "SpyInfiltrated", "Tag=T", "BuildingType=Fact")
        self.assertEqual(r.returncode, 1)
        self.assertIn("mutually exclusive", r.stdout)
        self.assertIn("Condition.SpyInfiltrated/Tag:", r.stdout)

    def test_optional_and_group_fields_are_not_required(self):
        for kind, name, fields in [
            ("condition", "SpyInfiltrated", ["BuildingType=Fact", "By=Players"]),
            ("action", "DropZoneFlare", ["Waypoint=98"]),
            ("action", "DropZoneFlare", ["Region=Beach"]),
            ("order", "Follow", ["Tag=Target"]),
            ("order", "Attack", ["Quarry=Harvesters"]),
            ("condition", "CratePickedUp", []),
            ("condition", "AllBridgesDestroyed", []),
            ("action", "EvacuateCivilians", []),
            ("action", "RevealMap", []),
        ]:
            r = check(kind, name, *fields)
            self.assertEqual((r.returncode, r.stdout), (0, "ok\n"), (name, fields))

    def test_duplicate_and_malformed_fields(self):
        r = check("condition", "RegionOccupied", "Region=A", "Region=B", "House=Players")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout, "Condition.RegionOccupied/Region: duplicate field\n")
        r = check("order", "Wait", "Seconds")
        self.assertEqual(r.returncode, 1)
        self.assertIn("/Seconds: expected Key=Value", r.stdout)
        r = check("order", "Wait", "=5")
        self.assertEqual(r.returncode, 1)
        self.assertIn("expected Key=Value", r.stdout)
        r = check("order", "Wait", "Seconds=5", "Seconds=5")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout, "Order.Wait/Seconds: duplicate field\n")

    def test_multiple_problems_are_sorted_one_per_line(self):
        r = check("condition", "RegionOccupied", "Region=A", "Min=x", "Class=Bad", "Zed=1")
        self.assertEqual(r.returncode, 1)
        lines = r.stdout.splitlines()
        self.assertEqual(lines, sorted(lines))
        prefixes = [line.split(":")[0] for line in lines]
        self.assertEqual(prefixes, [
            "Condition.RegionOccupied/Class",
            "Condition.RegionOccupied/House",
            "Condition.RegionOccupied/Min",
            "Condition.RegionOccupied/Zed",
        ])

    def test_unknown_kind_is_usage_error(self):
        r = check("weapon", "Move")
        self.assertEqual(r.returncode, 2)
        self.assertEqual(r.stdout, "")


class DescribeTests(unittest.TestCase):
    def test_describe_every_entry_matches_export(self):
        cat = ms2_check.load_catalogue()
        for coll, kind in (("conditions", "condition"), ("actions", "action"), ("orders", "order")):
            for name, entry in cat[coll].items():
                r = run_cli("describe", "--kind", kind, "--name", name)
                self.assertEqual(r.returncode, 0, name)
                self.assertEqual(json.loads(r.stdout), entry)
                self.assertEqual(r.stdout, ms2_check.canonical_json(entry))

    def test_describe_unknown_name(self):
        r = run_cli("describe", "--kind", "order", "--name", "Teleport")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout, "")
        self.assertIn("Order.Teleport: unknown order name", r.stderr)


class CliSurfaceTests(unittest.TestCase):
    def test_help_lists_only_three_commands(self):
        r = run_cli("--help")
        self.assertEqual(r.returncode, 0)
        self.assertIn("{export,describe,check}", r.stdout)
        for forbidden in ("validate", "compile", "run", "simulate", "parse-map"):
            self.assertNotIn(forbidden, r.stdout)
        for command in ("export", "describe", "check"):
            self.assertEqual(run_cli(command, "--help").returncode, 0, command)

    def test_imports_are_standard_library_only(self):
        tree = ast.parse(SCRIPT.read_text(encoding="utf-8"))
        imported = set()
        for node in ast.walk(tree):
            if isinstance(node, ast.Import):
                imported.update(alias.name.split(".")[0] for alias in node.names)
            elif isinstance(node, ast.ImportFrom):
                if node.level:
                    self.fail("relative import in ms2_check.py")
                imported.add(node.module.split(".")[0])
        self.assertTrue(imported)
        self.assertTrue(imported <= set(sys.stdlib_module_names), imported - set(sys.stdlib_module_names))

    def test_only_three_subcommands_registered(self):
        parser = ms2_check.build_parser()
        sub = [action for action in parser._actions if hasattr(action, "choices") and action.choices]
        self.assertEqual(len(sub), 1)
        self.assertEqual(sorted(sub[0].choices), ["check", "describe", "export"])


class CatalogueIntegrityTests(unittest.TestCase):
    def setUp(self):
        self.cat = ms2_check.load_catalogue()

    def test_validate_catalogue_clean(self):
        self.assertEqual(ms2_check.validate_catalogue(self.cat), [])

    def test_detects_duplicate_field_names(self):
        cat = copy.deepcopy(self.cat)
        cat["actions"]["EvacuateCivilians"]["fields"] = [
            {"name": "Flag", "type": "boolean", "required": False},
            {"name": "Flag", "type": "boolean", "required": False},
        ]
        problems = ms2_check.validate_catalogue(cat)
        self.assertTrue(any("duplicate field Flag" in p for p in problems), problems)

    def test_detects_case_insensitive_duplicate_entry_names(self):
        cat = copy.deepcopy(self.cat)
        cat["orders"]["move"] = copy.deepcopy(cat["orders"]["Move"])
        cat["orders"]["move"]["name"] = "move"
        problems = ms2_check.validate_catalogue(cat)
        self.assertTrue(any("duplicate name" in p for p in problems), problems)

    def test_detects_bad_priority_kind_description_and_name(self):
        cat = copy.deepcopy(self.cat)
        cat["conditions"]["TagExists"]["priority"] = "P9"
        cat["conditions"]["TagExists"]["kind"] = "Toggle"
        cat["conditions"]["TagExists"]["description"] = "  "
        cat["actions"]["Win"]["name"] = "Lose"
        problems = ms2_check.validate_catalogue(cat)
        joined = "\n".join(problems)
        self.assertIn("Condition.TagExists: priority", joined)
        self.assertIn("Condition.TagExists: condition kind", joined)
        self.assertIn("Condition.TagExists: description", joined)
        self.assertIn("Action.Win: entry name field", joined)

    def test_detects_missing_enum_and_unknown_reference(self):
        cat = copy.deepcopy(self.cat)
        cat["conditions"]["RegionOccupied"]["fields"][2]["enum"] = "noSuchEnum"
        cat["orders"]["Escort"]["fields"][0]["reference"] = "widget"
        problems = ms2_check.validate_catalogue(cat)
        joined = "\n".join(problems)
        self.assertIn("Condition.RegionOccupied/Class: enum 'noSuchEnum' does not exist", joined)
        self.assertIn("Order.Escort/Tag: reference kind 'widget' is unknown", joined)

    def test_detects_broken_groups_and_bounds(self):
        cat = copy.deepcopy(self.cat)
        cat["orders"]["Move"]["oneOf"] = ["missingGroup"]
        cat["orders"]["Wait"]["fields"][0]["min"] = 10
        cat["orders"]["Wait"]["fields"][0]["max"] = 5
        problems = ms2_check.validate_catalogue(cat)
        joined = "\n".join(problems)
        self.assertIn("Order.Move: oneOf group 'missingGroup'", joined)
        self.assertIn("Order.Wait/Seconds: min exceeds max", joined)

    def test_detects_bad_caps_and_schema(self):
        cat = copy.deepcopy(self.cat)
        cat["schemaVersion"] = 2
        del cat["caps"]["rules"]
        cat["caps"]["tags"] = 0
        problems = ms2_check.validate_catalogue(cat)
        joined = "\n".join(problems)
        self.assertIn("schemaVersion must be 1", joined)
        self.assertIn("every cap must be a positive integer", joined)

    def test_boolean_field_supported_by_checker(self):
        cat = copy.deepcopy(self.cat)
        cat["actions"]["EvacuateCivilians"]["fields"] = [
            {"name": "Flag", "type": "boolean", "required": True}]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "catalogue.json"
            path.write_text(ms2_check.canonical_json(cat), encoding="utf-8")
            for value, code in (("true", 0), ("false", 0), ("yes", 1), ("1", 1)):
                r = run_cli("--catalogue", str(path), "check", "--kind", "action",
                            "--name", "EvacuateCivilians", "--field", "Flag=" + value)
                self.assertEqual(r.returncode, code, value)
                if code:
                    self.assertIn("Action.EvacuateCivilians/Flag: expected a boolean", r.stdout)

    def test_duplicate_json_key_in_file_is_rejected(self):
        text = CATALOGUE.read_text(encoding="utf-8")
        broken = text.replace('"schema": "ms2-catalogue",', '"schema": "ms2-catalogue",\n  "schema": "ms2-catalogue",', 1)
        self.assertNotEqual(broken, text)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "catalogue.json"
            path.write_text(broken, encoding="utf-8")
            with self.assertRaises(ms2_check.CatalogueError):
                ms2_check.load_catalogue(str(path))
            r = run_cli("--catalogue", str(path), "export")
            self.assertEqual(r.returncode, 2)
            self.assertIn("duplicate JSON key", r.stderr)


if __name__ == "__main__":
    unittest.main()
