#!/bin/sh
# Import new Markdown notes and category directories. Never delete or overwrite.
set -eu
if [ "$#" -ne 2 ]; then
    echo 'Usage: sync_obsidian.sh user@host:/absolute/vault/ /local/Obsidian/MindInk' >&2
    exit 2
fi
mkdir -p "$2"
exec /usr/bin/rsync -rt --ignore-existing --timeout=30 \
    -e '/usr/bin/ssh -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=10 -o ServerAliveCountMax=2' \
    --exclude='.*' --include='*/' --include='*.md' --exclude='*' \
    "$1" "$2/"
