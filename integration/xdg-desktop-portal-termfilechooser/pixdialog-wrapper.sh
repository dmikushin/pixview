#!/usr/bin/env sh
# Wrapper for pixdialog as xdg-desktop-portal file chooser backend.
# Invoked by xdg-desktop-portal-termfilechooser with portal protocol args.
# Protocol: multiple=$1 directory=$2 save=$3 path=$4 out=$5
set -e

multiple="$1"
directory="$2"
save="$3"
path="$4"
out="$5"

if [ "$save" = "1" ]; then
    filename="$(basename "$path" 2>/dev/null || echo "")"
    dir="$(dirname "$path" 2>/dev/null || echo "")"
    [ -d "$dir" ] || dir=""
    if [ -n "$dir" ]; then
        selected="$(pixdialog --save --filename "$filename" "$dir")" || true
    else
        selected="$(pixdialog --save --filename "$filename")" || true
    fi
elif [ "$directory" = "1" ]; then
    if [ -n "$path" ] && [ -d "$path" ]; then
        dir="$path"
    elif [ -n "$path" ] && [ -e "$path" ]; then
        dir="$(dirname "$path")"
    else
        dir=""
    fi
    if [ -n "$dir" ]; then
        selected="$(pixdialog --directory "$dir")" || true
    else
        selected="$(pixdialog --directory)" || true
    fi
elif [ "$multiple" = "1" ]; then
    if [ -n "$path" ] && [ -e "$path" ]; then
        dir="$(dirname "$path")"
    else
        dir=""
    fi
    if [ -n "$dir" ]; then
        selected="$(pixdialog --multiple "$dir")" || true
    else
        selected="$(pixdialog --multiple)" || true
    fi
else
    if [ -n "$path" ] && [ -e "$path" ]; then
        dir="$(dirname "$path")"
    else
        dir=""
    fi
    if [ -n "$dir" ]; then
        selected="$(pixdialog "$dir")" || true
    else
        selected="$(pixdialog)" || true
    fi
fi

if [ -n "$selected" ]; then
    printf '%s\n' "$selected" > "$out"
fi
