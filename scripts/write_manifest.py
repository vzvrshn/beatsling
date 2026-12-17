import argparse
import hashlib
import json
from pathlib import Path
from scripts.package import validate_tools


def write_manifest(root, platform, sources):
    root = Path(root)
    entries = []
    for path in sorted(root.rglob('*')):
        if path.is_file() and path.name != 'manifest.json':
            name = path.relative_to(root).as_posix()
            info = sources.get(name, sources.get('default', {}))
            with path.open('rb') as f:
                digest = hashlib.file_digest(f, 'sha256').hexdigest()
            entries.append({'file': name, 'sha256': digest, **info})
    (root / 'manifest.json').write_text(json.dumps({'platform': platform, 'files': entries}, indent=2), encoding='utf-8')
    validate_tools(root, platform)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('tools', type=Path)
    ap.add_argument('platform')
    args = ap.parse_args()
    sources = json.loads((args.tools / 'licenses/sources.json').read_text(encoding='utf-8-sig'))
    write_manifest(args.tools, args.platform, sources)
