#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

if [[ $EUID -eq 0 ]]; then
    echo "This script should be run as your normal user, not with sudo." >&2
    exit 1
fi

if command -v sudo >/dev/null 2>&1; then
    if [[ -n "${SUDO_ASKPASS:-}" && -x "${SUDO_ASKPASS}" ]]; then
        sudo -A -v
        run_sudo() {
            sudo -A "$@"
        }
    else
        sudo -v
        run_sudo() {
            sudo "$@"
        }
    fi
else
    echo "sudo is not installed." >&2
    exit 1
fi

if ! command -v g++ >/dev/null 2>&1; then
    echo "g++ is not installed." >&2
    echo "Install it with: sudo apt install g++" >&2
    exit 1
fi

if ! id -nG "$USER" | tr ' ' '\n' | grep -qx input; then
    echo "Adding $USER to the input group..."
    run_sudo usermod -aG input "$USER"
    echo "You must log out and back in for this group change to take effect."
else
    echo "$USER is already in the input group."
fi

if command -v setfacl >/dev/null 2>&1; then
    found_device=false
    for device in /dev/input/event*; do
        [[ -e "$device" ]] || continue
        found_device=true
        run_sudo setfacl -m "u:$USER:rw" "$device"
    done
    if [[ "$found_device" == true ]]; then
        echo "Temporary read/write access was granted to /dev/input/event*."
    fi
else
    echo "setfacl is not installed; log out and back in after joining the input group."
fi

echo "Building ahegao-linux..."
make

if command -v paplay >/dev/null 2>&1; then
    echo "Sound player: paplay"
elif command -v pw-play >/dev/null 2>&1; then
    echo "Sound player: pw-play"
elif command -v aplay >/dev/null 2>&1; then
    echo "Sound player: aplay"
else
    echo "No supported sound player found." >&2
    echo "Install one with: sudo apt install pulseaudio-utils" >&2
    echo "or: sudo apt install pipewire-audio-client-libraries" >&2
    echo "or: sudo apt install alsa-utils" >&2
fi

echo "Setup complete. Run: ./ahegao-linux"
