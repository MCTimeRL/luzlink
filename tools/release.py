"""Creates or updates a GitHub release (draft or published pre-release) for acuteflower/luzlink.

    python tools\\release.py 0.12.0-rc.1 [--publish] [--prerelease]

Uses git's credential helper for acuteflower (never writes credentials to disk).
"""
import argparse
import hashlib
import json
import os
import subprocess
import urllib.error
import urllib.request
from pathlib import Path

REPO = '/repos/acuteflower/luzlink'
repo = Path(__file__).resolve().parents[1]
dist = repo / 'dist'


def token():
    ask = b'protocol=https\nhost=github.com\nusername=acuteflower\n\n'
    out = subprocess.run(['git', 'credential', 'fill'], input=ask, stdout=subprocess.PIPE, check=True,
                         env={**os.environ, 'GIT_TERMINAL_PROMPT': '0', 'GCM_INTERACTIVE': 'never'}).stdout
    return dict(l.split(b'=', 1) for l in out.splitlines() if b'=' in l)[b'password'].decode()


TOKEN = token()


def api(path, method='GET', data=None, upload=None):
    if not (path == '/user' or path == REPO or path.startswith(REPO + '/')):
        raise ValueError(path)
    headers = {'Authorization': 'Bearer ' + TOKEN, 'Accept': 'application/vnd.github+json',
               'User-Agent': 'luzlink-release', 'X-GitHub-Api-Version': '2022-11-28'}
    base = 'https://api.github.com'
    if upload is not None:
        base, data = 'https://uploads.github.com', upload
        headers['Content-Type'] = 'application/octet-stream'
    elif data is not None:
        data = json.dumps(data).encode()
        headers['Content-Type'] = 'application/json'
    try:
        with urllib.request.urlopen(urllib.request.Request(base + path, data, headers, method=method), timeout=120) as r:
            body = r.read()
            return json.loads(body) if body else {}
    except urllib.error.HTTPError as e:
        raise SystemExit(f'{method} {path}: {e.code} {e.read().decode()[:400]}')


def head():
    return subprocess.run(['git', 'rev-parse', 'origin/main'], cwd=repo, capture_output=True, text=True, check=True).stdout.strip()


def main():
    p = argparse.ArgumentParser()
    p.add_argument('version', nargs='?', default='0.19.2')
    p.add_argument('--publish', action='store_true', help='Publish instead of draft')
    p.add_argument('--prerelease', action='store_true', help='Mark release as pre-release')
    args = p.parse_args()

    version = args.version
    tag = 'v' + version
    is_pre = args.prerelease or ('-' in version)
    zip_name = f'LuzLink-v{version}-win64.zip'
    comp_name = f'LuzLink-v{version}-component-win64.zip'
    files = [dist / n for n in (zip_name, comp_name, 'LuzLink.asi', 'SHA256SUMS.txt')]
    missing = [f.name for f in files if not f.exists()]
    if missing:
        raise SystemExit(f'Missing in dist: {missing}. Run tools\\package.ps1 -Version {version} first.')

    if api('/user')['login'].lower() != 'acuteflower':
        raise SystemExit('git credentials are not acuteflower\'s')

    sha_zip = hashlib.sha256((dist / zip_name).read_bytes()).hexdigest()
    sha_comp = hashlib.sha256((dist / comp_name).read_bytes()).hexdigest()
    notes_file = repo / '.github' / 'release-notes' / f'{tag}.md'
    if notes_file.exists():
        notes = notes_file.read_text(encoding='utf-8').strip()
        notes = notes.replace('{{SHA_ZIP}}', sha_zip).replace('{{SHA_COMP}}', sha_comp)
    else:
        notes = f'''**Windows x64 · GTA VI offline story mode (VODKA) · Requires LuzHook >= 1.0.0-rc.2**

Two-player co-op for GTA VI story mode: Jason and Lucia over an encrypted, reliable UDP channel (Protocol 5).

## Downloads

| File | Description |
|---|---|
| **`{zip_name}`** | Full 1-click bundle (`Install-LuzLink.cmd`, `LuzHook.dll`, `LuzLink.asi`, manifest, docs). |
| `{comp_name}` | Component archive (`mods\\Luz\\...`) for automated updaters. |
| `LuzLink.asi` | Standalone plugin binary for manual updates in `mods\\Luz`. |
| `SHA256SUMS.txt` | SHA-256 checksums. |

SHA-256 (`{zip_name}`): `{sha_zip}`  
SHA-256 (`{comp_name}`): `{sha_comp}`

[Changelog](https://github.com/acuteflower/luzlink/blob/main/CHANGELOG.md) · [Luz Family](https://github.com/acuteflower/luz)'''

    release = next((r for r in api(REPO + '/releases') if r['tag_name'] == tag), None)
    fields = dict(tag_name=tag, target_commitish=head(), name=f'LuzLink {version}', body=notes,
                  draft=not args.publish, prerelease=is_pre)
    if release:
        release = api(f'{REPO}/releases/{release["id"]}', 'PATCH', fields)
    else:
        release = api(REPO + '/releases', 'POST', fields)

    have = {a['name']: a for a in release.get('assets', [])}
    for name, asset in have.items():
        if name not in {f.name for f in files}:
            api(f'{REPO}/releases/assets/{asset["id"]}', 'DELETE')
            print('removed', name)
    for f in files:
        if f.name in have:
            api(f'{REPO}/releases/assets/{have[f.name]["id"]}', 'DELETE')
        api(f'{REPO}/releases/{release["id"]}/assets?name={f.name}', 'POST', upload=f.read_bytes())
        print('uploaded', f.name)
    print('published' if args.publish else 'draft', release['html_url'])


if __name__ == '__main__':
    main()
