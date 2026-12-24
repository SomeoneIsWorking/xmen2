"""Which release a package is, and whose signature its updates carry.

CMake keeps a cache entry in a kept build folder, so both are said on every
configure: a package built after an update test must not keep the test's
version or its public key.
"""

from __future__ import annotations

import argparse
import re

VERSION = re.compile(r"\d+\.\d+\.\d+")


def add_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--release-version", default="", metavar="MAJOR.MINOR.PATCH",
                        help="the release this is a package of; without it the game never replaces itself")
    parser.add_argument("--test-update-key", default="", metavar="PUBLIC-KEY",
                        help="tools/update_check.py's own key instead of the release keys")


def arguments(args: argparse.Namespace) -> list[str]:
    """The same choice, for a tool this one starts."""
    return [f"--release-version={args.release_version}",
            f"--test-update-key={args.test_update_key}"]


def cmake_options(release_version: str = "", test_update_key: str = "") -> list[str]:
    if release_version and VERSION.fullmatch(release_version) is None:
        raise SystemExit(f"--release-version must be MAJOR.MINOR.PATCH, got {release_version!r}")
    # -U drops a kept entry, so CMakeLists.txt's own keys return.
    keys = f"-DX2_UPDATE_KEYS={test_update_key}" if test_update_key else "-UX2_UPDATE_KEYS"
    return [f"-DX2_RELEASE_VERSION={release_version}", keys]
