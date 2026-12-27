"""Build the release body and sha256sum manifest from the same packages."""

import hashlib
import os
import re
import sys
from pathlib import Path


def render(version, dist, changelog, repo_url):
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError("Expected a three-part version")
    prefix = f"TailSON-{version}-"
    packages = {
        "Windows x64": prefix + "windows-x64.zip",
        "Linux x86_64": prefix + "linux-x86_64.tar.gz",
        "Android": prefix + "android.apk",
    }
    if (dist / (prefix + "android-debug.apk")).is_file():
        del packages["Android"]
        packages["Android (debug)"] = prefix + "android-debug.apk"
    files = {p.name for p in dist.iterdir()} - {"SHA256SUMS.txt"}
    if files != set(packages.values()):
        raise ValueError(f"Missing or unexpected assets: {files ^ set(packages.values())}")

    hashes = {}
    for name in sorted(files):
        with (dist / name).open("rb") as package:
            hashes[name] = hashlib.file_digest(package, "sha256").hexdigest()
    manifest = "".join(f"{digest}  {name}\n" for name, digest in hashes.items())

    changes = []
    found = False
    for line in changelog.splitlines():
        if line.startswith("## ["):
            if found:
                break
            found = line.startswith(f"## [{version}]")
        elif found:
            changes.append(line)
    base = f"{repo_url}/releases/download/v{version}"
    body = []
    if notes := "\n".join(changes).strip():
        body.extend(["## 변경사항", "", notes, ""])
    body.extend(["## 다운로드", "", "| 플랫폼 | 파일 |", "|---|---|"])
    for platform, name in packages.items():
        body.append(f"| {platform} | [{name}]({base}/{name}) |")
    body.extend(["", "<details>", "<summary>SHA-256 체크섬 확인하기</summary>", ""])
    for platform, name in packages.items():
        body.append(f"- {platform} — `{hashes[name]}`")
    body.extend(["", f"[SHA256SUMS.txt]({base}/SHA256SUMS.txt)", "", "</details>"])
    return "\n".join(body) + "\n", manifest


if __name__ == "__main__":
    dist = Path("dist")
    repo = f"{os.environ['GITHUB_SERVER_URL']}/{os.environ['GITHUB_REPOSITORY']}"
    body, manifest = render(sys.argv[1], dist, Path("CHANGELOG.md").read_text(encoding="utf-8"), repo)
    (dist / "SHA256SUMS.txt").write_text(manifest, encoding="ascii", newline="\n")
    Path("notes.md").write_text(body, encoding="utf-8", newline="\n")
