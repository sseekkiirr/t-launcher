#!/bin/bash
set -e
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
if [ ! -x node_modules/.bin/electron ] || [ ! -d node_modules/ssh2-streams ]; then npm ci; fi
[ -f node_modules/electron/path.txt ] || node node_modules/electron/install.js
npm run dev
