#!/bin/bash

# This allows you to drag and drop a file into the terminal
INPUT="$1"

if [ -z "$INPUT" ]; then
    echo "Drag and drop a file onto the terminal after typing the script name."
    exit 1
fi

# Creates output name by removing extension and adding _roku.mp4
OUTPUT="${INPUT%.*}.mp4"

ffmpeg -i "$INPUT" \
  -c:v libx264 \
  -pix_fmt yuv420p \
  -preset medium \
  -crf 22 \
  -c:a copy \
  "$OUTPUT"

echo "Process Complete: $OUTPUT"
