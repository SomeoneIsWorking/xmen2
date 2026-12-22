#!/usr/bin/env python3
"""A packaged --no-window start with no game chosen is refused, not shown."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


def main() -> int:
    binary = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as home:
        environment = {name: value for name, value in os.environ.items()
                       if name != "GAME_PC_DIR"}
        for name in ("HOME", "APPDATA", "XDG_CONFIG_HOME", "XDG_DATA_HOME"):
            environment[name] = home
        # With the setup screen open the run would wait here for a player.
        environment["SDL_VIDEODRIVER"] = "dummy"
        result = subprocess.run(
            [str(binary), "--appimage", "--no-window"], env=environment,
            text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            timeout=30, check=False)
    assert result.returncode == 3, (result.returncode, result.stdout)
    assert "does not open the setup screen" in result.stdout, result.stdout
    print("hidden setup: refused without opening the setup screen")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
