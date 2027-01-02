#!/usr/bin/env python3
"""Offline MS2 catalogue exporter, describer and single-operation checker (M1).

Standard library only. This tool checks one catalogue operation at a time; it
is not a map validator and never reads maps, resolves references or simulates.
"""
import argparse
import json
import os
import re
import sys

CATALOGUE_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "catalogue.json")
KINDS = ("condition", "action", "order")
KIND_LABEL = {"condition": "Condition", "action": "Action", "order": "Order"}
COLLECTION = {"condition": "conditions", "action": "actions", "order": "orders"}
PRIORITIES = ("P0", "P1", "P2")
CONDITION_KINDS = ("Edge", "Level")
FIELD_TYPES = ("integer", "enum", "reference", "boolean")
REFERENCE_KINDS = (
    "region", "tag", "house", "type", "buildingType", "variable", "timer",
    "objective", "team", "rule", "message", "sound", "speech", "theme",
    "movie", "special", "orderSet", "stream",
)
INT_RE = re.compile(r"^-?[0-9]+$")
NAME_RE = re.compile(r"^[A-Za-z][A-Za-z0-9_]*$")
BOOL_VALUES = ("true", "false")


class CatalogueError(Exception):
    pass


def _no_duplicate_keys(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise CatalogueError("duplicate JSON key %r" % key)
        obj[key] = value
    return obj


def load_catalogue(path=None):
    """Load catalogue.json, rejecting duplicate JSON keys."""
    with open(path or CATALOGUE_PATH, "r", encoding="utf-8") as handle:
        text = handle.read()
    try:
        return json.loads(text, object_pairs_hook=_no_duplicate_keys)
    except CatalogueError:
        raise
    except ValueError as exc:
        raise CatalogueError("invalid catalogue JSON: %s" % exc)


def canonical_json(obj):
    return json.dumps(obj, sort_keys=True, indent=2, ensure_ascii=False) + "\n"


def validate_catalogue(cat):
    """Return a sorted list of integrity problems for a catalogue object."""
    problems = []
    if not isinstance(cat, dict):
        return ["catalogue: root must be an object"]
    if cat.get("schema") != "ms2-catalogue":
        problems.append("catalogue: schema must be 'ms2-catalogue'")
    if cat.get("schemaVersion") != 1:
        problems.append("catalogue: schemaVersion must be 1")
    enums = cat.get("enums")
    if not isinstance(enums, dict):
        problems.append("catalogue: enums must be an object")
        enums = {}
    for ename, values in enums.items():
        if not isinstance(values, list) or not values:
            problems.append("enum %s: must be a non-empty list" % ename)
            continue
        seen = set()
        for value in values:
            if not isinstance(value, str) or not value:
                problems.append("enum %s: values must be non-empty strings" % ename)
            elif value in seen:
                problems.append("enum %s: duplicate value %r" % (ename, value))
            seen.add(value)
    caps = cat.get("caps")
    if not isinstance(caps, dict) or not caps:
        problems.append("catalogue: caps must be a non-empty object")
    elif any(isinstance(v, bool) or not isinstance(v, int) or v <= 0 for v in caps.values()):
        problems.append("catalogue: every cap must be a positive integer")
    seen_names = {}
    for kind in KINDS:
        coll_name = COLLECTION[kind]
        coll = cat.get(coll_name)
        if not isinstance(coll, dict):
            problems.append("catalogue: %s must be an object" % coll_name)
            continue
        for name in sorted(coll):
            entry = coll[name]
            label = "%s.%s" % (KIND_LABEL[kind], name)
            if not isinstance(name, str) or not NAME_RE.match(name):
                problems.append("%s: invalid entry name" % label)
            folded = name.casefold()
            if folded in seen_names:
                problems.append("%s: duplicate name (case-insensitive) with %s" % (label, seen_names[folded]))
            else:
                seen_names[folded] = label
            if not isinstance(entry, dict):
                problems.append("%s: entry must be an object" % label)
                continue
            if entry.get("name") != name:
                problems.append("%s: entry name field must match its key" % label)
            if entry.get("priority") not in PRIORITIES:
                problems.append("%s: priority must be one of %s" % (label, ", ".join(PRIORITIES)))
            desc = entry.get("description")
            if not isinstance(desc, str) or not desc.strip():
                problems.append("%s: description must be non-empty" % label)
            if kind == "condition" and entry.get("kind") not in CONDITION_KINDS:
                problems.append("%s: condition kind must be Edge or Level" % label)
            fields = entry.get("fields")
            if not isinstance(fields, list):
                problems.append("%s: fields must be a list" % label)
                continue
            field_names = {}
            for field in fields:
                if not isinstance(field, dict):
                    problems.append("%s: field must be an object" % label)
                    continue
                fname = field.get("name")
                if not isinstance(fname, str) or not NAME_RE.match(fname or ""):
                    problems.append("%s: invalid field name %r" % (label, fname))
                    continue
                if fname in field_names:
                    problems.append("%s: duplicate field %s" % (label, fname))
                field_names[fname] = field
                if not isinstance(field.get("required"), bool):
                    problems.append("%s/%s: required must be a boolean" % (label, fname))
                ftype = field.get("type")
                if ftype not in FIELD_TYPES:
                    problems.append("%s/%s: unknown field type %r" % (label, fname, ftype))
                    continue
                if ftype == "integer":
                    for bound in ("min", "max"):
                        if bound in field and (isinstance(field[bound], bool) or not isinstance(field[bound], int)):
                            problems.append("%s/%s: %s must be an integer" % (label, fname, bound))
                    if "min" in field and "max" in field and field["min"] > field["max"]:
                        problems.append("%s/%s: min exceeds max" % (label, fname))
                if ftype == "enum":
                    ename = field.get("enum")
                    if ename not in enums:
                        problems.append("%s/%s: enum %r does not exist" % (label, fname, ename))
                if ftype == "reference" or "reference" in field:
                    rkind = field.get("reference")
                    if rkind not in REFERENCE_KINDS:
                        problems.append("%s/%s: reference kind %r is unknown" % (label, fname, rkind))
                if "group" in field and (not isinstance(field["group"], str) or not field["group"]):
                    problems.append("%s/%s: group must be a non-empty string" % (label, fname))
            groups = {}
            for fname, field in field_names.items():
                if "group" in field:
                    groups.setdefault(field["group"], []).append(fname)
            one_of = entry.get("oneOf", [])
            if not isinstance(one_of, list):
                problems.append("%s: oneOf must be a list" % label)
                one_of = []
            for group in one_of:
                members = groups.get(group, [])
                if len(members) < 2:
                    problems.append("%s: oneOf group %r must contain at least two fields" % (label, group))
                if any(field_names[m].get("required") for m in members):
                    problems.append("%s: oneOf group %r members must be optional" % (label, group))
            for group, members in groups.items():
                if group not in one_of and len(members) < 2:
                    problems.append("%s: group %r must contain at least two fields" % (label, group))
    return sorted(problems)


def _parse_fields(raw_fields):
    """Split --field Key=Value tokens. Returns (pairs, problems)."""
    pairs = []
    problems = []
    for token in raw_fields:
        if "=" not in token:
            problems.append(("/%s" % token, "expected Key=Value"))
            continue
        key, value = token.split("=", 1)
        if not key:
            problems.append(("/%s" % token, "expected Key=Value"))
            continue
        pairs.append((key, value))
    return pairs, problems


def _check_value(field, value, enums):
    ftype = field["type"]
    if ftype == "integer":
        if not INT_RE.match(value):
            return "expected an integer, got %r" % value
        number = int(value)
        if "min" in field and number < field["min"]:
            return "value %d is below minimum %d" % (number, field["min"])
        if "max" in field and number > field["max"]:
            return "value %d is above maximum %d" % (number, field["max"])
        return None
    if ftype == "boolean":
        if value not in BOOL_VALUES:
            return "expected a boolean (true or false), got %r" % value
        return None
    if ftype == "enum":
        allowed = enums.get(field["enum"], [])
        if value in allowed:
            return None
        if field.get("reference") == "house" and NAME_RE.match(value):
            return None
        if field.get("reference") == "house":
            return "invalid house value %r (expected a house filter %s or a house name)" % (
                value, "/".join(allowed))
        return "invalid %s value %r (expected one of: %s)" % (
            field["enum"], value, ", ".join(allowed))
    if ftype == "reference":
        if value == "":
            return "expected a %s name, got an empty value" % field["reference"]
        if not NAME_RE.match(value):
            return "expected a %s name, got %r" % (field["reference"], value)
        return None
    return "unsupported field type %r" % ftype


def check_operation(cat, kind, name, raw_fields):
    """Check one operation. Returns a sorted list of '<Kind>.<Name>/<Field>: <reason>' lines."""
    label = "%s.%s" % (KIND_LABEL[kind], name)
    coll = cat.get(COLLECTION[kind], {})
    entry = coll.get(name)
    if entry is None:
        return ["%s: unknown %s name" % (label, kind)]
    fields = {field["name"]: field for field in entry.get("fields", [])}
    enums = cat.get("enums", {})
    pairs, problems = _parse_fields(raw_fields)
    supplied = {}
    for key, value in pairs:
        if key in supplied:
            problems.append(("/%s" % key, "duplicate field"))
            continue
        supplied[key] = value
        if key not in fields:
            problems.append(("/%s" % key, "unknown field"))
    for fname in sorted(fields):
        field = fields[fname]
        if field.get("required") and fname not in supplied:
            problems.append(("/%s" % fname, "missing required field"))
    for key in sorted(supplied):
        field = fields.get(key)
        if field is None:
            continue
        reason = _check_value(field, supplied[key], enums)
        if reason:
            problems.append(("/%s" % key, reason))
    for group in entry.get("oneOf", []):
        members = sorted(f for f, field in fields.items() if field.get("group") == group)
        present = [m for m in members if m in supplied]
        if len(present) == 0:
            problems.append(("/%s" % group, "exactly one of %s is required" % ", ".join(members)))
        elif len(present) > 1:
            for extra in present[1:]:
                problems.append(("/%s" % extra, "mutually exclusive arguments: %s cannot be combined with %s (group %s)" % (
                    extra, present[0], group)))
    return sorted("%s%s: %s" % (label, suffix, reason) for suffix, reason in problems)


def _write_stdout(text):
    data = text.encode("utf-8")
    if hasattr(sys.stdout, "buffer"):
        sys.stdout.buffer.write(data)
        sys.stdout.buffer.flush()
    else:
        sys.stdout.write(text)


def _find_entry(cat, kind, name):
    return cat.get(COLLECTION[kind], {}).get(name)


def cmd_export(args, cat):
    _write_stdout(canonical_json(cat))
    return 0


def cmd_describe(args, cat):
    entry = _find_entry(cat, args.kind, args.name)
    if entry is None:
        sys.stderr.write("%s.%s: unknown %s name\n" % (KIND_LABEL[args.kind], args.name, args.kind))
        return 1
    _write_stdout(canonical_json(entry))
    return 0


def cmd_check(args, cat):
    problems = check_operation(cat, args.kind, args.name, args.field or [])
    if problems:
        _write_stdout("".join(line + "\n" for line in problems))
        return 1
    _write_stdout("ok\n")
    return 0


def build_parser():
    parser = argparse.ArgumentParser(
        prog="ms2_check.py",
        description="Offline MS2 typed catalogue exporter, describer and single-operation checker.")
    parser.add_argument("--catalogue", default=None, help=argparse.SUPPRESS)
    sub = parser.add_subparsers(dest="command", metavar="{export,describe,check}")
    sub.required = True
    p_export = sub.add_parser("export", help="print canonical catalogue JSON")
    p_export.set_defaults(func=cmd_export)
    p_desc = sub.add_parser("describe", help="print one catalogue entry")
    p_desc.add_argument("--kind", required=True, choices=KINDS)
    p_desc.add_argument("--name", required=True)
    p_desc.set_defaults(func=cmd_describe)
    p_chk = sub.add_parser("check", help="check one operation's typed arguments")
    p_chk.add_argument("--kind", required=True, choices=KINDS)
    p_chk.add_argument("--name", required=True)
    p_chk.add_argument("--field", action="append", default=[], metavar="Key=Value")
    p_chk.set_defaults(func=cmd_check)
    return parser


def main(argv=None):
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        cat = load_catalogue(getattr(args, "catalogue", None))
    except (CatalogueError, OSError) as exc:
        sys.stderr.write("ms2_check.py: %s\n" % exc)
        return 2
    return args.func(args, cat)


if __name__ == "__main__":
    sys.exit(main())
