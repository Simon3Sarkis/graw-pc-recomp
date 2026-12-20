"""Checks packaging/recomplauncher.json against RecompLauncher's schema without jsonschema (nothing to install).

Covers the keywords the schema uses (draft-07 subset): type, enum, const, required, properties,
additionalProperties, propertyNames, items, contains, min/maxItems, uniqueItems, minLength, pattern, minimum,
maximum, exclusiveMinimum, allOf, anyOf, not, if/then, $ref ("format" is a note only, as in jsonschema).

  python tools/check_manifest.py [manifest] [schema]
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "packaging" / "recomplauncher.json"
SCHEMA = ROOT.parent / "_shared" / "recomplauncher-docs" / "recomplauncher.schema.json"

TYPES = {
    "object": lambda v: isinstance(v, dict),
    "array": lambda v: isinstance(v, list),
    "string": lambda v: isinstance(v, str),
    "boolean": lambda v: isinstance(v, bool),
    "integer": lambda v: isinstance(v, int) and not isinstance(v, bool),
    "number": lambda v: isinstance(v, (int, float)) and not isinstance(v, bool),
    "null": lambda v: v is None,
}


class Checker:
    def __init__(self, schema):
        self.root = schema

    def resolve(self, ref):
        node = self.root
        for part in ref.lstrip("#/").split("/"):
            node = node[part.replace("~1", "/").replace("~0", "~")]
        return node

    def errors(self, value, schema, path="$"):
        if schema is True or schema == {}:
            return []
        if schema is False:
            return [f"{path}: not allowed"]
        out = []
        if "$ref" in schema:
            out += self.errors(value, self.resolve(schema["$ref"]), path)
        t = schema.get("type")
        if t is not None:
            types = t if isinstance(t, list) else [t]
            if not any(TYPES[x](value) for x in types):
                return out + [f"{path}: should be {t}, is {type(value).__name__}"]
        if "enum" in schema and value not in schema["enum"]:
            out.append(f"{path}: {value!r} not one of {schema['enum']}")
        if "const" in schema and value != schema["const"]:
            out.append(f"{path}: should be {schema['const']!r}")
        if isinstance(value, dict):
            for key in schema.get("required", []):
                if key not in value:
                    out.append(f"{path}: missing {key!r}")
            props = schema.get("properties", {})
            for key, v in value.items():
                if key in props:
                    out += self.errors(v, props[key], f"{path}.{key}")
                elif "additionalProperties" in schema:
                    out += self.errors(v, schema["additionalProperties"], f"{path}.{key}")
                if "propertyNames" in schema:
                    out += self.errors(key, schema["propertyNames"], f"{path}[key {key!r}]")
        if isinstance(value, list):
            if "items" in schema:
                for i, v in enumerate(value):
                    out += self.errors(v, schema["items"], f"{path}[{i}]")
            if "contains" in schema and not any(not self.errors(v, schema["contains"]) for v in value):
                out.append(f"{path}: no item matches 'contains'")
            if len(value) < schema.get("minItems", 0):
                out.append(f"{path}: fewer than {schema['minItems']} items")
            if "maxItems" in schema and len(value) > schema["maxItems"]:
                out.append(f"{path}: more than {schema['maxItems']} items")
            if schema.get("uniqueItems"):
                seen = [json.dumps(v, sort_keys=True) for v in value]
                if len(seen) != len(set(seen)):
                    out.append(f"{path}: items not unique")
        if isinstance(value, str):
            if len(value) < schema.get("minLength", 0):
                out.append(f"{path}: shorter than {schema['minLength']}")
            if "pattern" in schema and not re.search(schema["pattern"], value):
                out.append(f"{path}: {value!r} doesn't match {schema['pattern']}")
        if TYPES["number"](value):
            if "minimum" in schema and value < schema["minimum"]:
                out.append(f"{path}: below {schema['minimum']}")
            if "maximum" in schema and value > schema["maximum"]:
                out.append(f"{path}: above {schema['maximum']}")
            if "exclusiveMinimum" in schema and value <= schema["exclusiveMinimum"]:
                out.append(f"{path}: not above {schema['exclusiveMinimum']}")
        for sub in schema.get("allOf", []):
            out += self.errors(value, sub, path)
        if "anyOf" in schema and all(self.errors(value, sub, path) for sub in schema["anyOf"]):
            out.append(f"{path}: matches none of anyOf")
        if "not" in schema and not self.errors(value, schema["not"], path):
            out.append(f"{path}: matches 'not'")
        if "if" in schema and not self.errors(value, schema["if"], path):
            out += self.errors(value, schema.get("then", True), path)
        elif "if" in schema and "else" in schema:
            out += self.errors(value, schema["else"], path)
        return out


def main():
    manifest = Path(sys.argv[1]) if len(sys.argv) > 1 else MANIFEST
    schema = Path(sys.argv[2]) if len(sys.argv) > 2 else SCHEMA
    errors = Checker(json.loads(schema.read_text(encoding="utf-8"))).errors(
        json.loads(manifest.read_text(encoding="utf-8")), json.loads(schema.read_text(encoding="utf-8")))
    for e in errors:
        print(e)
    print(f"{manifest.name}: {'passes' if not errors else f'{len(errors)} problem(s)'} ({schema.name})")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
