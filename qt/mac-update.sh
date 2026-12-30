#!/bin/sh
# Executed from the installed application's embedded resource.
set -eu
action=$1
current=$2
stage=$3
version=$4
next="$stage/t-launcher Qt.app"
exe=Contents/MacOS/t-launcher-qt
test ! -L "$current" || exit 1
test -f "$current/$exe" || test -f "$current/Contents/MacOS/t-launcher" || exit 1
if [ "$action" = prepare ]; then
    /usr/bin/ditto -x -k "$stage/update.zip" "$stage"
    test -d "$next" && test ! -L "$next"
    test -x "$next/$exe" && test -x "$next/Contents/MacOS/tl-files"
    plist="$next/Contents/Info.plist"
    test "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$plist")" = local.t-launcher.qt
    test "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$plist")" = "$version"
    /usr/bin/codesign --verify --deep --strict "$next"
    exit 0
fi
test "$action" = replace
pid=$5
backup="$current.backup-$(/usr/bin/uuidgen)"
launch() {
    if [ "$6" = check ]; then
        "$current/$exe" --ui-check || {
            status=$?
            echo "mac-update: $version ${current##*/} --ui-check failed (exit $status)" >&2
            return "$status"
        }
    else /usr/bin/open -n "$current"
    fi
}
swap() {
    i=0
    while kill -0 "$pid" 2>/dev/null; do
        i=$((i+1)); [ "$i" -le 600 ] || return 1; sleep 0.1
    done
    /bin/mv "$current" "$backup" || return 1
    if ! /bin/mv "$next" "$current"; then
        /bin/mv "$backup" "$current"
        return 1
    fi
    if ! launch "$@"; then
        /bin/mv "$current" "$next" && /bin/mv "$backup" "$current"
        return 1
    fi
    /bin/rm -rf "$backup" || return 1
    /bin/rm -f "$stage/update.zip"
    /bin/rmdir "$stage" || true
}
if ! swap "$@"; then
    if [ "$6" != check ]; then
        /usr/bin/osascript -e 'display alert "t-launcher" message "Не удалось установить обновление. Проверьте предыдущую версию рядом с приложением."'
    fi
    exit 1
fi
