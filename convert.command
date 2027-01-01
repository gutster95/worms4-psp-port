#!/bin/sh
# macOS: double-click in the Finder. Opens the converter in the browser.
cd "$(dirname "$0")" || exit 1
if ! command -v python3 >/dev/null; then
    echo "Python 3 is missing: https://www.python.org/downloads/macos/"
    read -r _; exit 1
fi
exec python3 converter/server.py
