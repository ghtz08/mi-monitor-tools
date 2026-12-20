#!/usr/bin/env python3
"""Offline checks for the runtime-root handoff documentation.

This script only reads local files. It does not run adb, execute research
artifacts, or modify documentation.
"""

from __future__ import annotations

import hashlib
import json
import re
import sys
from pathlib import Path
from urllib.parse import unquote


ROOT = Path(__file__).resolve().parents[1]
REQUIRED = [
    "AGENTS.md",
    "docs/README.md",
    "docs/validation-results.md",
    "docs/device-baseline.md",
    "docs/runtime-root-research.md",
    "docs/source-review.md",
    "docs/risk-and-rollback.md",
    "docs/runbook.md",
    "tools/validate_docs.py",
    "research/public-artifacts/README.md",
    "research/public-artifacts/boot.img.source.json",
]


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> int:
    failures: list[str] = []
    notes: list[str] = []

    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")

    missing = [name for name in REQUIRED if not (ROOT / name).is_file()]
    for name in missing:
        failures.append(f"missing required file: {name}")

    markdown_files = [
        ROOT / "AGENTS.md",
        ROOT / "ROOT_FEASIBILITY_AUDIT.md",
        *sorted((ROOT / "docs").glob("*.md")),
    ]
    markdown_files = [path for path in markdown_files if path.is_file()]
    local_link_count = 0
    external_link_count = 0
    for document in markdown_files:
        text = document.read_text(encoding="utf-8")
        for match in re.finditer(r"!?\[[^\]]*\]\(([^)\n]+)\)", text):
            raw_target = match.group(1).strip()
            if raw_target.startswith(("http://", "https://", "mailto:", "#")):
                external_link_count += 1
                continue
            target = raw_target.strip("<>").split(maxsplit=1)[0]
            target = unquote(target.split("#", 1)[0])
            if not target:
                continue
            local_link_count += 1
            candidate = (document.parent / target).resolve()
            try:
                candidate.relative_to(ROOT)
            except ValueError:
                failures.append(
                    f"link escapes workspace: {document.relative_to(ROOT)} -> {raw_target}"
                )
                continue
            if not candidate.exists():
                failures.append(
                    f"broken local link: {document.relative_to(ROOT)} -> {raw_target}"
                )

    # Raw evidence may contain device identifiers. Only the derived handoff
    # documents and the earlier sanitized audit are scanned here.
    privacy_files = [ROOT / "AGENTS.md", ROOT / "ROOT_FEASIBILITY_AUDIT.md"]
    privacy_files += sorted((ROOT / "docs").glob("*.md"))
    privacy_patterns = {
        "email address": re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}"),
        "UUID-like identifier": re.compile(
            r"\b[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-"
            r"[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\b"
        ),
        "MAC-like address": re.compile(r"\b(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}\b"),
        "ro.boot serial/assembly key with value": re.compile(
            r"(?:ro\.boot\.(?:serialno|Serial|assm_mn)\s*[=:]\s*)[0-9A-Za-z]{10,}"
        ),
    }
    for document in privacy_files:
        if not document.is_file():
            continue
        text = document.read_text(encoding="utf-8")
        for label, pattern in privacy_patterns.items():
            if pattern.search(text):
                failures.append(
                    f"privacy pattern ({label}) found in {document.relative_to(ROOT)}"
                )

    artifacts = ROOT / "research" / "public-artifacts"
    source_path = artifacts / "boot.img.source.json"
    quarantined = artifacts / "UNVERIFIED-DO-NOT-FLASH-boot.img.bin"
    if source_path.is_file():
        if (artifacts / "boot.img").exists():
            failures.append("unquarantined boot.img is present in public-artifacts")
        if quarantined.is_file():
            metadata = json.loads(source_path.read_text(encoding="utf-8"))
            if quarantined.stat().st_size != int(metadata["bytes"]):
                failures.append("quarantined image size differs from source metadata")
            if sha256(quarantined) != metadata["sha256"]:
                failures.append("quarantined image SHA-256 differs from source metadata")
            notes.append("quarantined third-party image matches its recorded SHA-256")
        else:
            notes.append(
                "quarantined third-party image absent locally (not tracked; see source metadata)"
            )

    artifact_manifest = ROOT / "work" / "runtime-root" / "provenance" / "artifacts.json"
    if artifact_manifest.is_file():
        metadata = json.loads(artifact_manifest.read_text(encoding="utf-8"))
        downloads = metadata.get("downloads", [])
        if not downloads:
            failures.append("artifact provenance manifest lists no downloads")
        checked_downloads = 0
        for item in downloads:
            path = (ROOT / item["path"]).resolve()
            try:
                path.relative_to(ROOT)
            except ValueError:
                failures.append(f"artifact path escapes workspace: {item['path']}")
                continue
            if not path.is_file():
                notes.append(
                    f"listed artifact absent locally (not tracked): {item['name']}"
                )
                continue
            if path.stat().st_size != int(item["bytes"]):
                failures.append(f"artifact size mismatch: {item['name']}")
            if sha256(path) != item["sha256"]:
                failures.append(f"artifact hash mismatch: {item['name']}")
            checked_downloads += 1
        notes.append(f"downloaded artifact hashes checked: {checked_downloads}")
    else:
        failures.append("artifact provenance manifest is missing")

    if not failures:
        print("VALIDATION PASS")
    else:
        print("VALIDATION FAIL")
    print(f"required files checked: {len(REQUIRED)}")
    print(f"markdown files scanned: {len(markdown_files)}")
    print(f"local links checked: {local_link_count}")
    print(f"external links observed (not fetched): {external_link_count}")
    for note in notes:
        print(note)
    print(
        "handoff privacy scan: "
        + ("PASS" if not any("privacy pattern" in item for item in failures) else "FAIL")
    )
    for failure in failures:
        print(f"ERROR: {failure}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
