"""Verify local Unreal content against the public source snapshot."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
CONTENT = Path('unreal/CarSim/Content/VehicleLab')
MANIFEST = 'content-manifest.json'


def content_hashes(folder):
    hashes = {}
    for path in sorted(folder.rglob('*')):
        if path.suffix.lower() not in {'.umap', '.uasset', '.ubulk', '.uexp'}:
            continue
        name = path.relative_to(folder).as_posix()
        if path.is_symlink() or not path.is_file() or path.resolve() != path.absolute():
            raise ValueError(f'Expected an ordinary content file: {name}')
        digest = hashlib.sha256()
        with path.open('rb') as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b''):
                digest.update(block)
        hashes[name] = digest.hexdigest()
    return hashes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=ROOT / CONTENT, help='VehicleLab asset folder')
    args = parser.parse_args()
    if not (ROOT / MANIFEST).is_file():
        parser.error('Run the copy of this script in the exported source repository.')
    expected = json.loads((ROOT / MANIFEST).read_text(encoding='utf-8'))
    actual = content_hashes(args.content.resolve())
    if not actual:
        sys.exit(f'Missing game content. Place the matching assets in {args.content}.')
    problems = []
    for name in sorted(expected.keys() | actual.keys()):
        if name not in actual:
            problems.append(f'Missing: {name}')
        elif name not in expected:
            problems.append(f'Extra: {name}')
        elif expected[name] != actual[name]:
            problems.append(f'Changed: {name}')
    if problems:
        sys.exit('\n'.join(problems))
    print(f'All {len(expected)} content files match the source snapshot.')


if __name__ == '__main__':
    main()
