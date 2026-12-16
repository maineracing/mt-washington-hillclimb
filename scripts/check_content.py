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


def inventory(original, updates, actual, forest, profile):
    """Choose whole sets only. A partially installed update must fail verification."""
    expected = original.copy()
    selected = []
    for key in ('summer', 'mini_rally'):
        batch = updates[key]
        changed = any(actual.get(k) != original.get(k) for k in batch)
        if profile == 'full' or (profile == 'auto' and changed):
            expected.update(batch)
            selected.append(key)
    if profile == 'full' or (profile == 'auto' and forest):
        expected.update({'../Pond/' + k: v for k, v in updates['forest'].items()})
        selected.append('forest')
    return expected, selected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=ROOT / CONTENT, help='VehicleLab asset folder')
    parser.add_argument('--profile', choices=('auto', 'release', 'full'), default='auto',
                        help='Recognize complete update sets, require v0.24.0, or require all updates')
    args = parser.parse_args()
    if not all((ROOT / name).is_file() for name in (MANIFEST, 'content-updates.json')):
        parser.error('Run the copy of this script in the exported source repository.')
    original = json.loads((ROOT / MANIFEST).read_text(encoding='utf-8'))
    actual = content_hashes(args.content.resolve())
    if not actual:
        sys.exit(f'Missing game content. Place the matching assets in {args.content}.')
    updates = json.loads((ROOT / 'content-updates.json').read_text(encoding='utf-8'))
    pond = args.content.resolve().parent / 'Pond'
    if pond.is_symlink() or (pond.exists() and (not pond.is_dir() or pond != pond.resolve())):
        sys.exit('Expected an ordinary Pond content directory.')
    forest = content_hashes(pond) if pond.is_dir() else {}
    expected, selected = inventory(original, updates, actual, forest, args.profile)
    actual.update({'../Pond/' + name: digest for name, digest in forest.items()})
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
    print(f'All {len(expected)} files verified against v0.24.0 plus {", ".join(selected) or "no updates"}.')
    if 'forest' not in selected:
        print('Optional forest pack absent. The enhanced forest materials will not be available.')


if __name__ == '__main__':
    main()
