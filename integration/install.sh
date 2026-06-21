#!/usr/bin/env sh
# Install pixdialog as the system file chooser via xdg-desktop-portal.
#
# Prerequisites:
#   - pixdialog must be installed and on $PATH (run `sudo meson install -C build`)
#   - xdg-desktop-portal-termfilechooser must be installed
#     (AUR: xdg-desktop-portal-termfilechooser-hunkyburrito-git, or similar)
#
# This script copies the integration files to your XDG config directories
# and restarts the portal services.
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME/.config}"

# 1. termfilechooser backend config + wrapper
mkdir -p "$CONFIG_HOME/xdg-desktop-portal-termfilechooser"
install -m 755 "$SCRIPT_DIR/xdg-desktop-portal-termfilechooser/pixdialog-wrapper.sh" \
    "$CONFIG_HOME/xdg-desktop-portal-termfilechooser/pixdialog-wrapper.sh"

# Substitute __HOME__ placeholder with actual $HOME in config
sed "s|__HOME__|$HOME|g" \
    "$SCRIPT_DIR/xdg-desktop-portal-termfilechooser/config" \
    > "$CONFIG_HOME/xdg-desktop-portal-termfilechooser/config"

# 2. portal preference: route FileChooser to termfilechooser
mkdir -p "$CONFIG_HOME/xdg-desktop-portal"
install -m 644 "$SCRIPT_DIR/xdg-desktop-portal/portals.conf" \
    "$CONFIG_HOME/xdg-desktop-portal/portals.conf"

# 3. Restart portal services to apply
systemctl --user restart xdg-desktop-portal-termfilechooser.service xdg-desktop-portal.service

echo "Installed pixdialog as system file chooser."
echo "Config files:"
echo "  $CONFIG_HOME/xdg-desktop-portal-termfilechooser/config"
echo "  $CONFIG_HOME/xdg-desktop-portal-termfilechooser/pixdialog-wrapper.sh"
echo "  $CONFIG_HOME/xdg-desktop-portal/portals.conf"
