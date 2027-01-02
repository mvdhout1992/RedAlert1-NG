#!/usr/bin/env python3
"""Unit tests for the scripted-runner trace parser, expectations and simulation hash.

These tests do not launch the game; they cover the comparison logic used by the
R2 orders and presentation checks in tools/ms2/run_scripted.py.
"""

import json
import os
import unittest

import run_scripted as runner

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
FIXTURES = os.path.join(ROOT, "tests", "ms2", "fixtures", "r2")

SAMPLE = "\n".join([
    "tick=1 fired rule=BeachContact",
    "tick=1 action rule=BeachContact entry=Action.1.SetObjective result=ok",
    "tick=1 action rule=BeachContact entry=Action.2.Message result=ok",
    "tick=1 presentation kind=Message houses=1 detail=BeachHeld",
    "tick=2 action rule=AutoMoveToBridge entry=Action.1.CreateTeam result=ok",
    "tick=2 team=PlayerBridge instance=0 members=3 started",
    "tick=2 command kind=CreateTeam target=PlayerBridge result=ok",
    "tick=2 team=PlayerBridge step=1 order=1:Move result=started",
    "tick=3 team=PlayerBridge step=1 order=1:Move result=arrived",
    "tick=4 team=Transporter step=1 order=1:Load result=done passengers=1 onmap=0",
    "tick=6 team=Transporter step=2 order=1:Unload result=done passengers=0 onmap=1",
    "tick=8 team=Builder step=1 order=1:Deploy result=done building=FACT",
    "tick=30 command kind=ReinforceTeam target=Reinf result=skipped reason=team-max",
    "tick=30 team=Spinner step=1 order=1:Goto result=skipped reason=step-limit",
    "tick=552 fired rule=ForwardHQCaptured",
    "tick=552 action rule=ForwardHQCaptured entry=Action.1.SetVariable result=ok",
    "tick=552 action rule=ForwardHQCaptured entry=Action.2.Win result=ok",
    "tick=552 command kind=Win target=Players result=ok",
    "tick=552 result=win",
])

WITHOUT_PRESENTATION = "\n".join(line for line in SAMPLE.splitlines()
                                 if "Message" not in line and "presentation" not in line)


class TraceParserTests(unittest.TestCase):
    def test_parses_r2_records(self):
        trace = runner.parse_trace(SAMPLE)
        self.assertEqual(len(trace["fires"]), 2)
        self.assertEqual(trace["teams"], [{"tick": 2, "team": "PlayerBridge", "instance": 0, "members": 3}])
        self.assertEqual(trace["orders"][0], {"tick": 2, "team": "PlayerBridge", "step": 1, "sub": 1,
                                              "order": "Move", "result": "started"})
        self.assertEqual(trace["orders"][1]["result"], "arrived")
        self.assertEqual(trace["orders"][2]["detail"], "passengers=1 onmap=0")
        self.assertEqual(trace["orders"][3]["detail"], "passengers=0 onmap=1")
        self.assertEqual(trace["orders"][4]["detail"], "building=FACT")
        self.assertEqual(trace["orders"][5]["reason"], "step-limit")
        self.assertEqual(trace["commands"][1], {"tick": 30, "kind": "ReinforceTeam", "target": "Reinf",
                                                "result": "skipped", "reason": "team-max"})
        self.assertEqual(trace["presentations"], [{"tick": 1, "kind": "Message", "houses": "1",
                                                   "detail": "BeachHeld"}])
        self.assertEqual(trace["results"], [{"tick": 552, "result": "win"}])

    def test_simulation_hash_ignores_presentation(self):
        main = runner.parse_trace(SAMPLE)
        without = runner.parse_trace(WITHOUT_PRESENTATION)
        self.assertEqual(runner.simulation_hash(main), runner.simulation_hash(without))
        self.assertTrue(main["presentations"])

    def test_simulation_hash_detects_state_change(self):
        main = runner.simulation_hash(runner.parse_trace(SAMPLE))
        changed = runner.simulation_hash(runner.parse_trace(SAMPLE.replace("tick=2 team=PlayerBridge step=1 order=1:Move result=started",
                                                                            "tick=3 team=PlayerBridge step=1 order=1:Move result=started")))
        self.assertNotEqual(main, changed)


class ExpectationTests(unittest.TestCase):
    def check(self, expect, text):
        trace = runner.parse_trace(text)
        problems = []
        runner.check_trace_expectations(expect, trace, "", problems)
        return problems

    def test_orders_commands_presentations(self):
        expect = {
            "orders": [{"tick": 3, "team": "PlayerBridge", "order": "Move", "result": "arrived"},
                       {"team": "Spinner", "result": "skipped", "reason": "step-limit"}],
            "commands": [{"tick": 30, "kind": "ReinforceTeam", "result": "skipped", "reason": "team-max"}],
            "presentations": [{"tick": 1, "kind": "Message", "detail": "BeachHeld"}],
            "results": [{"tick": 552, "result": "win"}],
            "teamStarts": [{"team": "PlayerBridge", "members": 3}],
        }
        self.assertEqual(self.check(expect, SAMPLE), [])

    def test_missing_records_are_reported(self):
        expect = {"orders": [{"team": "Mover", "order": "Move", "result": "timeout"}],
                  "commands": [{"kind": "Lose", "result": "ok"}],
                  "presentations": [{"kind": "PlayMusic", "detail": "BIGF226M"}]}
        problems = self.check(expect, SAMPLE)
        self.assertEqual(len(problems), 3)

    def test_forbidden_records_are_reported(self):
        expect = {"forbidOrders": [{"team": "PlayerBridge", "order": "Move", "result": "arrived"}],
                  "forbidCommands": [{"kind": "CreateTeam", "target": "PlayerBridge", "result": "ok"}]}
        problems = self.check(expect, SAMPLE)
        self.assertEqual(len(problems), 2)


class ActionHashTests(unittest.TestCase):
    def test_raw_action_hash_ignores_presentation_and_numbers(self):
        main = runner.parse_trace(SAMPLE)
        self.assertTrue(main["presentations"])
        with_message = "\n".join(SAMPLE.splitlines())
        without_message = "\n".join(line for line in SAMPLE.splitlines()
                                     if "Message" not in line and "presentation" not in line)
        self.assertEqual(runner.action_hash(with_message), runner.action_hash(without_message))
        self.assertEqual(runner.action_hash(SAMPLE + "\nms2 actionhash=0000000000000000 tick=1\n"),
                         runner.action_hash(SAMPLE))

    def test_raw_action_hash_normalises_action_entry_numbers(self):
        a = "tick=1 action rule=R entry=Action.1.SetVariable result=ok\n"
        b = "tick=1 action rule=R entry=Action.7.SetVariable result=ok\n"
        self.assertEqual(runner.action_hash(a), runner.action_hash(b))
        self.assertNotEqual(runner.action_hash(a), runner.action_hash(
            "tick=1 action rule=R entry=Action.1.SetObjective result=ok\n"))

    def test_raw_action_hash_detects_simulation_change(self):
        changed = SAMPLE.replace("tick=3 team=PlayerBridge step=1 order=1:Move result=arrived",
                                 "tick=4 team=PlayerBridge step=1 order=1:Move result=arrived")
        self.assertNotEqual(runner.action_hash(SAMPLE), runner.action_hash(changed))

    def test_engine_hash_and_save_report_parsing(self):
        output = "\n".join([
            "INFO : noise",
            "MS2 actionhash=0123456789abcdef tick=300 exit=0",
            "ms2: saved C:\\tmp\\x.sav at tick 300 ms2chunk=yes",
        ])
        self.assertEqual(runner.engine_action_hash(output),
                         {"hash": "0123456789abcdef", "tick": 300, "exit": 0})
        self.assertEqual(runner.saved_report(output),
                         {"path": "C:\\tmp\\x.sav", "tick": 300, "chunk": "yes"})
        self.assertIsNone(runner.engine_action_hash("INFO : noise"))
        self.assertEqual(runner.action_hash(""), "%016x" % runner.ACTION_HASH_OFFSET)

    def test_peer_spawn_text(self):
        text = runner.peer_spawn("Alpha", 0, 0, 12345, True, "Beta", 1, 1, 12346, "m.mpr", 7)
        self.assertIn("IsSinglePlayer=No", text)
        self.assertIn("Scenario=m.mpr", text)
        self.assertIn("Name=Alpha", text)
        self.assertIn("Port=12345", text)
        self.assertIn("Host=Yes", text)
        self.assertIn("Seed=7", text)
        self.assertIn("[Other1]", text)
        self.assertIn("Name=Beta", text)
        self.assertIn("Ip=127.0.0.1", text)


class FixtureContractTests(unittest.TestCase):
    def load(self, name):
        return json.load(open(os.path.join(FIXTURES, name), "r", encoding="utf-8"))

    def test_r2_expectations_cover_gate_checks(self):
        win = self.load("bridgehead_win.expect.json")
        lose = self.load("bridgehead_lose.expect.json")
        orders = self.load("orders.expect.json")
        self.assertEqual(win["expectResult"], "win")
        self.assertEqual(lose["expectResult"], "lose")
        self.assertIn("resultTick", win)
        self.assertIn("resultTick", lose)
        self.assertEqual(win["presentationFreeMap"], "bridgehead_win_nopres.ini")
        for name in ("bridgehead_win.ini", "bridgehead_lose.ini", "bridgehead_win_nopres.ini", "orders.ini"):
            self.assertTrue(os.path.isfile(os.path.join(FIXTURES, name)), name)
        with open(os.path.join(FIXTURES, "bridgehead_win_nopres.ini"), "r", encoding="latin-1") as handle:
            free_text = handle.read()
        self.assertNotIn(".Type = Message", free_text.replace(" = ", " = ").replace("= ", "= "))
        self.assertNotIn(".Type=Message", free_text)
        covered = {(o["team"], o["order"], o["result"]) for o in orders["orders"]}
        for order in ("Move", "Attack", "Guard", "Patrol", "Wait", "Stop", "Hunt", "Deploy",
                      "Unload", "Load", "Retreat", "Goto"):
            self.assertTrue(any(o[1] == order for o in covered), order)
        self.assertTrue(any(o[1] == "Move" and o[2] == "arrived" for o in covered))
        self.assertTrue(any(o[1] == "Move" and o[2] == "unreachable" for o in covered))
        self.assertTrue(any(o[1] in ("Wait", "Guard") and o[2] == "timeout" for o in covered))
        self.assertTrue(any(o[1] == "Goto" and o[2] == "goto" for o in covered))
        self.assertTrue(any(o.get("reason") == "step-limit" for o in orders["orders"]))
        self.assertIn("Attack", {(o["team"], o["order"])[1] for o in win["orders"]})
        details = {(o["team"], o["order"], o.get("detail")) for o in orders["orders"]}
        self.assertIn(("Transporter", "Load", "passengers=1 onmap=0"), details)
        self.assertIn(("Transporter", "Unload", "passengers=0 onmap=1"), details)
        deploy = [o for o in orders["orders"] if o["team"] == "Builder" and o["order"] == "Deploy"]
        self.assertTrue(deploy and deploy[0].get("detail", "").startswith("building="))
        transporter = [o["order"] for o in orders["orders"] if o["team"] == "Transporter"]
        self.assertLess(transporter.index("Load"), transporter.index("Unload"))
        self.assertLess(transporter.index("Unload"), transporter.index("Stop"))

    def test_r3_peer_fixtures(self):
        r3 = os.path.join(ROOT, "tests", "ms2", "fixtures", "r3")
        peers = open(os.path.join(r3, "peers.ini"), "r", encoding="latin-1").read()
        mismatch = open(os.path.join(r3, "peers_mismatch.ini"), "r", encoding="latin-1").read()
        expect = json.load(open(os.path.join(r3, "peers.expect.json"), "r", encoding="utf-8"))
        self.assertNotEqual(peers, mismatch)
        self.assertEqual(peers.count("FinishClock = Seconds=3"), 1)
        self.assertEqual(mismatch.count("FinishClock = Seconds=4"), 1)
        self.assertEqual(peers.replace("FinishClock = Seconds=3", "FinishClock = Seconds=4"), mismatch)
        self.assertEqual(expect["expectResult"], "win")
        self.assertEqual(expect["resultTick"], 45)
        self.assertNotIn("Prebuilt", peers)


if __name__ == "__main__":
    unittest.main()
