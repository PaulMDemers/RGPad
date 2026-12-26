#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
host=10.1.1.2
nic=$(route -n get "$host" | awk '/interface:/ {print $2}')
port=$(networksetup -listallhardwareports | awk '/Hardware Port: Anbernic RG-350M/{getline; print $2}')
if ! printf '%s\n' "$port" | grep -Fxq "${nic:-none}"; then
    echo "Waiting for Adam ECM on the Anbernic RG-350M network interface." >&2
    exit 1
fi
mkdir -p .tools
exec ssh -T -o ConnectTimeout=5 -o ServerAliveInterval=5 -o ServerAliveCountMax=2 \
    -o NumberOfPasswordPrompts=1 -o UserKnownHostsFile=.tools/adam_known_hosts \
    -o StrictHostKeyChecking=accept-new "od@$host" "$@"
