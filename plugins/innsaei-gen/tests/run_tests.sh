#!/bin/sh
# Builds and runs the Linux tests. Needs g++, ffmpeg/ffprobe with HAP, curl, python3.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
mkdir -p "$WORK/media"
ffmpeg -v error -y -f lavfi -i "testsrc2=size=1280x720:rate=30:duration=3" -c:v libx264 -pix_fmt yuv420p "$WORK/media/clip.mp4"
ffmpeg -v error -y -f lavfi -i "testsrc2=size=1024x1024" -frames:v 1 "$WORK/media/still.png"
g++ -std=c++17 -O1 -Wall -Wextra -o "$WORK/tests" "$HERE/tests.cpp" "$HERE"/../src/Models.cpp "$HERE"/../src/Util.cpp \
  "$HERE"/../src/Config.cpp "$HERE"/../src/Conform.cpp "$HERE"/../src/HapCache.cpp "$HERE"/../src/Job.cpp \
  "$HERE"/../src/PlatformPosix.cpp -pthread
PORT=$((20000 + $$ % 20000))
python3 "$HERE/mock_higgsfield.py" $PORT "$WORK/media" "$WORK/mock.log" &
MOCK=$!
trap 'kill $MOCK 2>/dev/null; rm -rf "$WORK"' EXIT
sleep 0.7
"$WORK/tests" "$WORK" $PORT
