#!/usr/bin/env python3
import argparse
import csv
import os
import re
import shutil
import subprocess
import sys
from datetime import datetime
from pathlib import Path

INPUT_DIR = "INPUT"
OUTPUT_DIR = "OUTPUT"
GENERATED_DIR = "CHIPS_GENERATED"
PROBE_SUFFIX = ".probes"
INDEX_FILE = "index.csv"
TMP_SUFFIX = "__chipstest"
RECAP_SUFFIX = "_test_recap.txt"

FROMFILE_RE = re.compile(r'\bfromfile\s*\(\s*"((?:[^"\\]|\\.)*)"')


def mask_comments_and_strings(text):
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        if text.startswith("//", i):
            while i < n and text[i] != "\n":
                out[i] = " "
                i += 1
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            end = n if end < 0 else end + 2
            for k in range(i, end):
                if text[k] != "\n":
                    out[k] = " "
            i = end
        elif text[i] == '"':
            i += 1
            while i < n and text[i] != '"':
                if text[i] == "\\":
                    out[i] = "_"
                    i += 1
                if i < n and text[i] != "\n":
                    out[i] = "_"
                i += 1
            i += 1
        else:
            i += 1
    return "".join(out)


def line_col(text, pos):
    line = text.count("\n", 0, pos) + 1
    col = pos - (text.rfind("\n", 0, pos) + 1) + 1
    return line, col


def statement_start(masked, pos):
    i = pos - 1
    while i >= 0 and masked[i] not in ";{}":
        i -= 1
    i += 1
    while i < pos and masked[i].isspace():
        i += 1
    return i


def find_fromfiles(text):
    masked = mask_comments_and_strings(text)
    result = []
    for m in FROMFILE_RE.finditer(text):
        if masked[m.start()] != "f":
            continue
        line, col = line_col(text, statement_start(masked, m.start()))
        result.append((line, col, m.start(1), m.end(1)))
    return result


def rewrite_model(text, fromfiles, input_dir, model_dir):
    missing = []
    pieces, last = [], 0
    for line, col, start, end in fromfiles:
        path = input_dir / f"L{line}C{col}.csv"
        if not path.is_file():
            missing.append(path)
        pieces.append(text[last:start])
        pieces.append(Path(os.path.relpath(path.resolve(), model_dir.resolve())).as_posix().replace("\\", "\\\\").replace('"', '\\"'))
        last = end
    pieces.append(text[last:])
    return "".join(pieces), missing


def input_files(fromfiles, input_dir):
    return [input_dir / f"L{line}C{col}.csv" for line, col, _, _ in fromfiles]


def count_lines(path):
    with open(path) as f:
        return sum(1 for line in f if line.strip())


def component_folder(instance):
    name = instance.strip()
    name = re.sub(r"\[\s*([^\]]*?)\s*\]", r"_\1", name)
    return name.replace(".", "_")


def parse_location(location):
    m = re.search(r":(\d+):(\d+)\s*$", location)
    if not m:
        raise ValueError(f"bad location '{location}'")
    return int(m.group(1)), int(m.group(2))


def read_rows(path):
    with open(path, newline="") as f:
        rows = [[c.strip() for c in row] for row in csv.reader(f)]
    while rows and all(c == "" for c in rows[-1]):
        rows.pop()
    return rows


def compare_files(expected, generated):
    exp, gen = read_rows(expected), read_rows(generated)
    for i, (e, g) in enumerate(zip(exp, gen)):
        if e != g:
            return f"row {i + 1}: expected {','.join(e)} got {','.join(g)}"
    if len(exp) != len(gen):
        return f"length mismatch: expected {len(exp)} rows, got {len(gen)}"
    return None


def describe_dir(directory):
    if not directory.is_dir():
        return f"{directory} does not exist"
    entries = sorted(p.name + ("/" if p.is_dir() else "") for p in directory.iterdir())
    return f"{directory} contains: {', '.join(entries) or '(empty)'}"


def collect_generated(probe_dir):
    index = probe_dir / INDEX_FILE
    if not index.is_file():
        raise FileNotFoundError(f"missing {index}")
    mapping = {}
    with open(index, newline="") as f:
        for row in csv.DictReader(f):
            line, col = parse_location(row["location"])
            key = (component_folder(row["instance"]), f"L{line}C{col}.csv")
            mapping[key] = probe_dir / row["file"].strip()
    return mapping


def collect_expected(output_dir):
    mapping = {}
    for comp in sorted(p for p in output_dir.iterdir() if p.is_dir()):
        for f in sorted(comp.glob("*.csv")):
            mapping[(comp.name, f.name)] = f
    return mapping


def run_test(test, model, text, fromfiles, root, chipsc):
    input_dir = root / INPUT_DIR / test
    output_dir = root / OUTPUT_DIR / test
    if not output_dir.is_dir():
        return [f"missing expected output folder {output_dir}"]

    new_text, missing = rewrite_model(text, fromfiles, input_dir, root)
    if missing:
        return [f"missing input file {p}" for p in missing]

    tmp_model = root / f"{model.stem}{TMP_SUFFIX}{model.suffix}"
    tmp_probe = root / GENERATED_DIR / f"{tmp_model.stem}{PROBE_SUFFIX}"
    final_probe = root / GENERATED_DIR / f"{model.stem}{PROBE_SUFFIX}"
    shutil.rmtree(tmp_probe, ignore_errors=True)
    shutil.rmtree(final_probe, ignore_errors=True)

    cmd = [chipsc, tmp_model.name]
    counts = {p.name: count_lines(p) for p in input_files(fromfiles, input_dir)}
    if counts:
        max_ticks = max(counts.values())
        if len(set(counts.values())) > 1:
            print(f"warning: {test}: input files have different lengths {counts}, using {max_ticks}")
        cmd += ["--max-ticks", str(max_ticks)]

    tmp_model.write_text(new_text)
    try:
        sys.stdout.flush()
        proc = subprocess.run(cmd, cwd=root, stderr=subprocess.STDOUT)
    except OSError as e:
        return [f"cannot run {chipsc}: {e}"]
    finally:
        tmp_model.unlink(missing_ok=True)

    if proc.returncode != 0:
        return [f"chipsc exited with code {proc.returncode}"]
    if not tmp_probe.is_dir():
        return [
            f"no {tmp_probe.relative_to(root)} folder produced",
            describe_dir(root / GENERATED_DIR),
            describe_dir(tmp_probe),
        ]
    tmp_probe.rename(final_probe)

    try:
        generated = collect_generated(final_probe)
    except (FileNotFoundError, KeyError, ValueError) as e:
        return [str(e)]
    expected = collect_expected(output_dir)

    errors = []
    for key, exp_path in expected.items():
        gen_path = generated.get(key)
        label = f"{key[0]}/{key[1]}"
        if gen_path is None or not gen_path.is_file():
            errors.append(f"{label}: no generated probe file")
            continue
        diff = compare_files(exp_path, gen_path)
        if diff:
            errors.append(f"{label}: {diff}")
    for key in sorted(set(generated) - set(expected)):
        errors.append(f"{key[0]}/{key[1]}: generated but no expected file")
    return errors


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("model")
    ap.add_argument("tests", nargs="*")
    ap.add_argument("--chipsc", default="chipsc")
    ap.add_argument("--recap")
    args = ap.parse_args()

    model = Path(args.model).resolve()
    root = model.parent
    text = model.read_text()
    fromfiles = find_fromfiles(text)
    chipsc = shutil.which(args.chipsc) or args.chipsc
    if Path(chipsc).exists():
        chipsc = str(Path(chipsc).resolve())

    tests = args.tests or sorted(p.name for p in (root / INPUT_DIR).iterdir() if p.is_dir())
    if not tests:
        print(f"no tests found in {root / INPUT_DIR}")
        return 1

    results = []
    for test in tests:
        errors = run_test(test, model, text, fromfiles, root, chipsc)
        print(f"[{'PASS' if not errors else 'FAIL'}] {test}")
        for e in errors:
            print(f"    error: {e}")
        results.append((test, errors))

    failed = sum(1 for _, errors in results if errors)
    summary = f"{len(tests) - failed}/{len(tests)} tests passed"
    print(summary)

    recap_path = Path(args.recap) if args.recap else root / f"{model.stem}{RECAP_SUFFIX}"
    lines = [
        f"Model: {model}",
        f"Date: {datetime.now().isoformat(timespec='seconds')}",
        "",
    ]
    for test, errors in results:
        lines.append(f"[{'PASS' if not errors else 'FAIL'}] {test}")
        lines.extend(f"    error: {e}" for e in errors)
    lines += ["", summary, ""]
    recap_path.write_text("\n".join(lines))
    print(f"recap written to {recap_path}")
    return 1 if failed else 0

if __name__ == "__main__":
    sys.exit(main())