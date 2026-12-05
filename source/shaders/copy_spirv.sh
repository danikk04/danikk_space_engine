#!/bin/sh
set -eu

source_file="$1"
destination_file="$2"
stamp_file="$3"

mkdir -p "$(dirname "$destination_file")"
cp "$source_file" "$destination_file"
touch "$stamp_file"
