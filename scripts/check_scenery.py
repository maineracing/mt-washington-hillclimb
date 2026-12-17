"""Verify Mini Rally collision transforms exported with -SceneryAudit."""
import argparse
import csv
import hashlib
import math
from pathlib import Path

FIELDS = 'kind index x_m y_m z_m yaw_deg sx sy sz'.split()
COUNTS = (('tree', 4230), ('boulder', 660))
# Exact, newline-normalized Mac reference. Use a second file for numeric comparison.
REFERENCE = 'abfe623eb252d4720407ccb8657ef291c5d98bd7fef59d86c2bea76796a91f8d'


def read_layout(path, counts=COUNTS):
    with path.open(encoding='utf-8-sig', newline='') as stream:
        rows = csv.reader(stream, strict=True)
        if next(rows, None) != FIELDS:
            raise ValueError('Unexpected scenery header')
        result = {}
        for kind, count in counts:
            for index in range(count):
                row = next(rows, [])
                if len(row) != len(FIELDS) or row[:2] != [kind, str(index)]:
                    raise ValueError(f'Expected {kind} {index} at row {rows.line_num}')
                values = tuple(map(float, row[2:]))
                if not all(map(math.isfinite, values)) or min(values[-3:]) <= 0:
                    raise ValueError(f'Invalid transform for {kind} {index}')
                result[kind, index] = values
        if next(rows, None) is not None:
            raise ValueError('Unexpected extra instances')
    return result


def compare(reference, actual):
    if reference.keys() != actual.keys():
        raise ValueError('Different instance sets')
    for key, expected in reference.items():
        for field, a, b in zip(FIELDS[2:], expected, actual[key]):
            # 1 mm per axis, 0.01 degree around vertical, 0.0001 scale units.
            delta = abs(math.remainder(a-b, 360)) if field == 'yaw_deg' else abs(a-b)
            limit = 0.01 if field == 'yaw_deg' else 0.001 if field.endswith('_m') else 0.0001
            if delta > limit + 1e-10:
                raise ValueError(f'{key[0]} {key[1]} {field} expected {a}, got {b}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('reference', nargs='?', type=Path, help='Compare numerically instead of exact Mac digest')
    args = parser.parse_args()
    try:
        layout = read_layout(args.capture)
        digest = hashlib.sha256(args.capture.read_text(encoding='utf-8-sig').encode()).hexdigest()
        if args.reference:
            compare(read_layout(args.reference), layout)
        elif digest != REFERENCE:
            raise ValueError(f'Exact digest differs ({digest}). Compare against a reference CSV for tolerances.')
    except (OSError, ValueError, csv.Error) as exc:
        parser.exit(1, f'FAIL {exc}\n')
    print(f'PASS {len(layout)} ordered collision transforms. SHA-256 {digest}')


if __name__ == '__main__':
    main()
