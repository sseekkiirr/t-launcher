#!/bin/bash
set -e
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
[ -x node_modules/.bin/electron ] || npm ci
[ -f node_modules/electron/path.txt ] || node node_modules/electron/install.js
npm run dev
