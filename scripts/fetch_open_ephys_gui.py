#!/usr/bin/env python3
"""Download the Open Ephys plugin-GUI repository next to this plugin.

This helper is intentionally small and dependency-free so developers can fetch
Open Ephys headers without installing git. It downloads a GitHub source archive
and extracts it as ``plugin-GUI`` in the parent directory by default.
"""

from __future__ import annotations

import argparse
import shutil
import sys
import tempfile
import urllib.error
import urllib.request
import zipfile
from pathlib import Path

DEFAULT_REPOSITORIES = ("zzhmark/plugin-GUI", "open-ephys/plugin-GUI")
DEFAULT_BRANCHES = ("main", "master")


def archive_urls(repositories: list[str], branches: list[str]) -> list[str]:
    urls: list[str] = []
    for repository in repositories:
        for branch in branches:
            urls.extend(
                (
                    f"https://github.com/{repository}/archive/refs/heads/{branch}.zip",
                    f"https://codeload.github.com/{repository}/zip/refs/heads/{branch}",
                )
            )
    return urls


def download_archive(destination: Path, repositories: list[str], branches: list[str]) -> str:
    last_error: Exception | None = None
    request_headers = {"User-Agent": "OE-Plugin-LocalRef-build-helper/1.0"}

    for url in archive_urls(repositories, branches):
        try:
            print(f"Downloading {url}")
            request = urllib.request.Request(url, headers=request_headers)
            with urllib.request.urlopen(request, timeout=60) as response, destination.open("wb") as output:
                shutil.copyfileobj(response, output)
            if destination.stat().st_size == 0:
                raise RuntimeError("downloaded archive is empty")
            return url
        except (urllib.error.URLError, urllib.error.HTTPError, TimeoutError, RuntimeError) as error:
            last_error = error
            print(f"  failed: {error}", file=sys.stderr)

    raise RuntimeError(f"Could not download plugin-GUI archive. Last error: {last_error}")


def extract_archive(archive: Path, destination: Path, overwrite: bool) -> None:
    if destination.exists():
        if not overwrite:
            raise RuntimeError(f"{destination} already exists; pass --overwrite to replace it")
        shutil.rmtree(destination)

    with tempfile.TemporaryDirectory(prefix="plugin-gui-extract-") as temp_dir:
        temp_path = Path(temp_dir)
        with zipfile.ZipFile(archive) as zip_file:
            zip_file.extractall(temp_path)

        extracted_roots = [path for path in temp_path.iterdir() if path.is_dir()]
        if len(extracted_roots) != 1:
            raise RuntimeError(f"Expected one extracted repository directory, found {len(extracted_roots)}")

        shutil.move(str(extracted_roots[0]), destination)


def comma_separated_values(value: str) -> list[str]:
    return [item.strip() for item in value.split(",") if item.strip()]


def main() -> int:
    repo_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description="Fetch plugin-GUI as a zip archive for local Open Ephys plugin builds.")
    parser.add_argument(
        "--destination",
        type=Path,
        default=repo_root.parent / "plugin-GUI",
        help="Where to extract plugin-GUI; defaults to a sibling directory next to this plugin.",
    )
    parser.add_argument(
        "--github-repo",
        action="append",
        dest="github_repos",
        help="GitHub repository to try, e.g. zzhmark/plugin-GUI. Can be repeated. Defaults to zzhmark/plugin-GUI, then open-ephys/plugin-GUI.",
    )
    parser.add_argument(
        "--branches",
        default=",".join(DEFAULT_BRANCHES),
        help="Comma-separated branch names to try for each repository; defaults to main,master.",
    )
    parser.add_argument("--overwrite", action="store_true", help="Replace an existing destination directory.")
    args = parser.parse_args()

    repositories = args.github_repos if args.github_repos else list(DEFAULT_REPOSITORIES)
    branches = comma_separated_values(args.branches)
    if not branches:
        raise RuntimeError("At least one branch must be provided")

    with tempfile.TemporaryDirectory(prefix="plugin-gui-download-") as temp_dir:
        archive_path = Path(temp_dir) / "plugin-GUI.zip"
        source_url = download_archive(archive_path, repositories, branches)
        extract_archive(archive_path, args.destination.resolve(), args.overwrite)

    print(f"Downloaded {source_url}")
    print(f"Extracted plugin-GUI to {args.destination.resolve()}")
    print("Configure with: cmake -S . -B Build -DGUI_BASE_DIR=" + str(args.destination.resolve()))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
