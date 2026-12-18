#!/bin/bash
# Run only in a fresh disposable Ubuntu container. Never use the runner account.
set -euo pipefail
test -f /.dockerenv
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y --no-install-recommends sudo dbus dbus-daemon gnome-keyring libsecret-tools util-linux \
    libopengl0 libgl1 libegl1 libfontconfig1 libxkbcommon0 fonts-dejavu-core
echo "Creating temporary account"
useradd -m -s /bin/bash tltest
password=$(od -An -N24 -tx1 /dev/urandom | tr -d ' \n')
printf 'tltest:%s\n' "$password" | chpasswd
printf 'tltest ALL=(root) PASSWD: /usr/bin/id -un\n' > /etc/sudoers.d/tltest
chmod 440 /etc/sudoers.d/tltest
install -d -m 700 -o tltest -g tltest /tmp/tl-runtime
printf '%s\n' "$password" | runuser -u tltest -- env XDG_RUNTIME_DIR=/tmp/tl-runtime \
  dbus-run-session -- bash -ec '
    echo "Starting keyring"
    cd "$HOME"
    read -r password
    printf %s "$password" | gnome-keyring-daemon --unlock --components=secrets
    export LD_LIBRARY_PATH=/qt/lib QT_PLUGIN_PATH=/qt/plugins QT_QPA_PLATFORM=offscreen
    echo "Starting Qt test"
    printf "%s\n" "$password" | timeout 80 /test-terminal --sudo-check
  '
