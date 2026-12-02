#!/bin/bash
# The port's offline test runner (port/runner/runner.py), run from the repository's root.
# The .bat files next to this call it through WSL; see docs/runner.md.
cd "$(dirname "$0")/../.." || exit 1
exec python3 port/runner/runner.py "$@"
